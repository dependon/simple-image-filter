/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "annotationview.h"
#include "theme.h"

#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTimer>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxHistory = 100;

QRectF fittedImageRect(const QSize &imageSize, const QSize &widgetSize, double margin)
{
    if (imageSize.isEmpty() || widgetSize.isEmpty())
        return QRectF();
    const double aw = std::max(1.0, widgetSize.width() - margin * 2);
    const double ah = std::max(1.0, widgetSize.height() - margin * 2);
    const double s = std::min(aw / imageSize.width(), ah / imageSize.height());
    const double w = imageSize.width() * s;
    const double h = imageSize.height() * s;
    return QRectF((widgetSize.width() - w) / 2.0, (widgetSize.height() - h) / 2.0, w, h);
}

bool isLightColor(const QColor &c)
{
    return (0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF()) > 0.62;
}

bool hasModifier(const QMouseEvent *event, Qt::KeyboardModifier mod)
{
    return event->modifiers().testFlag(mod);
}

} // namespace

AnnotationView::AnnotationView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("annotationView"));
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::ArrowCursor);
    setBackgroundRole(QPalette::NoRole);

    m_widthByTool.insert(static_cast<int>(Annotation::Tool::Brush), 4);
    m_widthByTool.insert(static_cast<int>(Annotation::Tool::Highlight), 14);
    m_widthByTool.insert(static_cast<int>(Annotation::Tool::Line), 4);
    m_widthByTool.insert(static_cast<int>(Annotation::Tool::Arrow), 4);
    m_widthByTool.insert(static_cast<int>(Annotation::Tool::Rect), 4);
    m_widthByTool.insert(static_cast<int>(Annotation::Tool::RoundRect), 4);
    m_widthByTool.insert(static_cast<int>(Annotation::Tool::Ellipse), 4);

    m_textEdit = new QPlainTextEdit(this);
    m_textEdit->setObjectName(QStringLiteral("annotationTextEdit"));
    m_textEdit->setFrameShape(QFrame::NoFrame);
    m_textEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_textEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_textEdit->hide();
    m_textEdit->installEventFilter(this);
    connect(m_textEdit, &QPlainTextEdit::textChanged, this, [this] { adjustTextEditorSize(); });
}

// ============================ 数据与状态 ============================

void AnnotationView::setImage(const QImage &image)
{
    if (m_textEdit)
        m_textEdit->hide();
    m_editing = false;
    m_editExistingId = -1;

    m_base = image.isNull() ? QImage() : image.convertToFormat(QImage::Format_ARGB32);
    m_baseCache = QImage();
    m_objects.clear();
    m_undo.clear();
    m_redo.clear();
    m_selectedId = -1;
    m_nextId = 1;
    m_drag = DragState();
    m_draft = Annotation::Object();
    m_hasDraft = false;
    m_pressed = false;

    m_tool = Annotation::Tool::Select;
    m_color = QColor(0xF2, 0x55, 0x5A);
    m_fill = Annotation::FillMode::None;
    m_textSize = 28;
    m_textBold = true;
    m_textPlate = true;
    m_eraserSize = 28;

    updateCursor();
    update();
    emit stateChanged();
    emit historyChanged();
}

Annotation::Object *AnnotationView::findById(int id)
{
    for (Annotation::Object &o : m_objects) {
        if (o.id == id)
            return &o;
    }
    return nullptr;
}

const Annotation::Object *AnnotationView::findById(int id) const
{
    for (const Annotation::Object &o : m_objects) {
        if (o.id == id)
            return &o;
    }
    return nullptr;
}

bool AnnotationView::objectExists(int id) const
{
    return findById(id) != nullptr;
}

const Annotation::Object *AnnotationView::selectedObject() const
{
    return m_selectedId >= 0 ? findById(m_selectedId) : nullptr;
}

QColor AnnotationView::currentColor() const
{
    if (const Annotation::Object *o = selectedObject())
        return o->color;
    return m_color;
}

int AnnotationView::displayWidth() const
{
    const double s = std::max(1e-6, viewScale());
    if (const Annotation::Object *o = selectedObject()) {
        if (o->tool != Annotation::Tool::Text)
            return std::max(1, std::min(20, qRound(o->width * s)));
    }
    Annotation::Tool t = m_tool == Annotation::Tool::Select ? m_lastWidthTool : m_tool;
    if (t == Annotation::Tool::Text || t == Annotation::Tool::Eraser || t == Annotation::Tool::Select)
        t = Annotation::Tool::Brush;
    const int key = static_cast<int>(t);
    return std::max(1, std::min(20, m_widthByTool.value(key, 4)));
}

Annotation::FillMode AnnotationView::currentFill() const
{
    if (const Annotation::Object *o = selectedObject()) {
        if (Annotation::isShape(o->tool))
            return o->fill;
    }
    return m_fill;
}

int AnnotationView::displayTextSize() const
{
    const double s = std::max(1e-6, viewScale());
    if (const Annotation::Object *o = selectedObject()) {
        if (o->tool == Annotation::Tool::Text)
            return std::max(14, std::min(72, qRound(o->fontSize * s)));
    }
    return m_textSize;
}

bool AnnotationView::textBold() const
{
    if (const Annotation::Object *o = selectedObject()) {
        if (o->tool == Annotation::Tool::Text)
            return o->bold;
    }
    return m_textBold;
}

bool AnnotationView::textPlate() const
{
    if (const Annotation::Object *o = selectedObject()) {
        if (o->tool == Annotation::Tool::Text)
            return o->plate;
    }
    return m_textPlate;
}

QImage AnnotationView::mergedImage() const
{
    if (m_base.isNull())
        return QImage();
    return Annotation::renderScene(m_base, m_objects);
}

// ============================ 几何 ============================

QRectF AnnotationView::imageRect() const
{
    return fittedImageRect(m_base.size(), size(), 18);
}

double AnnotationView::viewScale() const
{
    const QRectF ir = imageRect();
    if (m_base.isNull() || ir.isEmpty() || m_base.width() <= 0)
        return 1.0;
    return ir.width() / m_base.width();
}

QPointF AnnotationView::widgetToImage(const QPointF &widgetPos) const
{
    const QRectF ir = imageRect();
    const double s = viewScale();
    if (ir.isEmpty() || m_base.isNull() || s <= 0.0)
        return QPointF();
    return QPointF((widgetPos.x() - ir.left()) / s, (widgetPos.y() - ir.top()) / s);
}

QPointF AnnotationView::imageToWidget(const QPointF &imagePos) const
{
    const QRectF ir = imageRect();
    const double s = viewScale();
    if (ir.isEmpty() || m_base.isNull() || s <= 0.0)
        return QPointF();
    return QPointF(ir.left() + imagePos.x() * s, ir.top() + imagePos.y() * s);
}

int AnnotationView::hitTestAt(const QPointF &imagePos) const
{
    return Annotation::hitTest(m_objects, imagePos, 4.0 / std::max(1e-6, viewScale()));
}

QRectF AnnotationView::selectedWidgetBox() const
{
    const Annotation::Object *o = selectedObject();
    if (!o || m_base.isNull())
        return QRectF();
    const QRectF box = Annotation::visualBBox(*o);
    if (!box.isValid())
        return QRectF();
    return QRectF(imageToWidget(box.topLeft()), imageToWidget(box.bottomRight())).normalized();
}

QRectF AnnotationView::selectionBox() const
{
    const QRectF b = selectedWidgetBox();
    return b.isValid() ? b.adjusted(-3, -3, 3, 3) : QRectF();
}

int AnnotationView::handleAt(const QPointF &widgetPos) const
{
    const QRectF box = selectionBox();
    if (!box.isValid())
        return -1;
    const QPointF corners[4] = {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()};
    for (int i = 0; i < 4; ++i) {
        if (std::hypot(widgetPos.x() - corners[i].x(), widgetPos.y() - corners[i].y()) <= 9.0)
            return i;
    }
    const QPointF delCenter(box.right() + 12.0, box.top() - 12.0);
    if (std::hypot(widgetPos.x() - delCenter.x(), widgetPos.y() - delCenter.y()) <= 12.0)
        return 4;
    return -1;
}

// ============================ 历史 ============================

void AnnotationView::pushUndo(const Snapshot &before)
{
    m_undo.append(before);
    while (m_undo.size() > kMaxHistory)
        m_undo.removeFirst();
    m_redo.clear();
    emit historyChanged();
}

void AnnotationView::undo()
{
    if (m_undo.isEmpty())
        return;
    if (m_editing)
        commitPendingText();
    m_redo.append(Snapshot{m_objects});
    m_objects = m_undo.takeLast().objects;
    if (!objectExists(m_selectedId))
        m_selectedId = -1;
    m_drag = DragState();
    m_hasDraft = false;
    m_pressed = false;
    update();
    emit stateChanged();
    emit historyChanged();
}

void AnnotationView::redo()
{
    if (m_redo.isEmpty())
        return;
    if (m_editing)
        commitPendingText();
    m_undo.append(Snapshot{m_objects});
    m_objects = m_redo.takeLast().objects;
    if (!objectExists(m_selectedId))
        m_selectedId = -1;
    m_drag = DragState();
    m_hasDraft = false;
    m_pressed = false;
    update();
    emit stateChanged();
    emit historyChanged();
}

// ============================ 工具与样式 ============================

void AnnotationView::setTool(Annotation::Tool tool)
{
    if (m_editing)
        commitPendingText();
    if (m_tool == tool)
        return;
    if (tool != Annotation::Tool::Select && tool != Annotation::Tool::Text && tool != Annotation::Tool::Eraser)
        m_lastWidthTool = tool;
    m_tool = tool;
    if (tool != Annotation::Tool::Select)
        m_selectedId = -1;
    if (tool == Annotation::Tool::Highlight) {
        if (!m_widthByTool.contains(static_cast<int>(tool)))
            m_widthByTool.insert(static_cast<int>(tool), 14);
        if (!Annotation::isHighlightFriendlyColor(m_color))
            m_color = QColor(0xFF, 0xD4, 0x3B);
    }
    m_drag = DragState();
    m_draft = Annotation::Object();
    m_hasDraft = false;
    m_pressed = false;
    updateCursor();
    update();
    emit stateChanged();
}

void AnnotationView::setColor(const QColor &color)
{
    if (!color.isValid())
        return;
    m_color = color;
    if (Annotation::Object *o = findById(m_selectedId)) {
        if (o->color != color) {
            const Snapshot before{m_objects};
            o = findById(m_selectedId);
            o->color = color;
            pushUndo(before);
        }
    }
    update();
    emit stateChanged();
}

void AnnotationView::setWidth(int px)
{
    if (m_tool == Annotation::Tool::Eraser) {
        setEraserSize(px);
        return;
    }
    px = std::max(1, std::min(20, px));
    if (Annotation::Object *o = findById(m_selectedId)) {
        if (o->tool != Annotation::Tool::Text) {
            const Snapshot before{m_objects};
            o = findById(m_selectedId);
            o->width = px / std::max(1e-6, viewScale());
            m_widthByTool.insert(static_cast<int>(o->tool), px);
            pushUndo(before);
            update();
            emit stateChanged();
            return;
        }
    }
    const Annotation::Tool t = m_tool == Annotation::Tool::Select ? m_lastWidthTool : m_tool;
    m_widthByTool.insert(static_cast<int>(t), px);
    update();
    emit stateChanged();
}

void AnnotationView::setEraserSize(int px)
{
    m_eraserSize = std::max(12, std::min(80, px));
    update();
    emit stateChanged();
}

void AnnotationView::setFill(Annotation::FillMode fill)
{
    m_fill = fill;
    if (Annotation::Object *o = findById(m_selectedId)) {
        if (Annotation::isShape(o->tool) && o->fill != fill) {
            const Snapshot before{m_objects};
            o = findById(m_selectedId);
            o->fill = fill;
            pushUndo(before);
        }
    }
    update();
    emit stateChanged();
}

void AnnotationView::setTextSize(int px)
{
    px = std::max(14, std::min(72, px));
    m_textSize = px;
    if (Annotation::Object *o = findById(m_selectedId)) {
        if (o->tool == Annotation::Tool::Text) {
            const Snapshot before{m_objects};
            o = findById(m_selectedId);
            o->fontSize = px / std::max(1e-6, viewScale());
            pushUndo(before);
        }
    }
    update();
    emit stateChanged();
}

void AnnotationView::setTextBold(bool bold)
{
    m_textBold = bold;
    if (Annotation::Object *o = findById(m_selectedId)) {
        if (o->tool == Annotation::Tool::Text && o->bold != bold) {
            const Snapshot before{m_objects};
            o = findById(m_selectedId);
            o->bold = bold;
            pushUndo(before);
        }
    }
    update();
    emit stateChanged();
}

void AnnotationView::setTextPlate(bool plate)
{
    m_textPlate = plate;
    if (Annotation::Object *o = findById(m_selectedId)) {
        if (o->tool == Annotation::Tool::Text && o->plate != plate) {
            const Snapshot before{m_objects};
            o = findById(m_selectedId);
            o->plate = plate;
            pushUndo(before);
        }
    }
    update();
    emit stateChanged();
}

// ============================ 对象操作 ============================

void AnnotationView::selectObject(int id)
{
    if (m_editing)
        commitPendingText();
    if (id >= 0 && !objectExists(id))
        id = -1;
    if (id == m_selectedId)
        return;
    m_selectedId = id;
    if (id >= 0 && m_tool != Annotation::Tool::Select)
        m_tool = Annotation::Tool::Select;
    m_drag = DragState();
    m_hasDraft = false;
    m_pressed = false;
    updateCursor();
    update();
    emit stateChanged();
}

void AnnotationView::deleteObject(int id)
{
    if (!objectExists(id))
        return;
    if (m_editing && m_editExistingId == id)
        cancelPendingText();
    const Snapshot before{m_objects};
    m_objects.erase(std::remove_if(m_objects.begin(), m_objects.end(),
                                   [id](const Annotation::Object &o) { return o.id == id; }),
                    m_objects.end());
    if (m_selectedId == id)
        m_selectedId = -1;
    m_drag = DragState();
    pushUndo(before);
    update();
    emit stateChanged();
}

void AnnotationView::deleteSelected()
{
    if (m_selectedId < 0)
        return;
    deleteObject(m_selectedId);
}

void AnnotationView::clearObjects()
{
    if (m_objects.isEmpty())
        return;
    if (m_editing)
        cancelPendingText();
    const Snapshot before{m_objects};
    m_objects.clear();
    m_selectedId = -1;
    m_drag = DragState();
    m_hasDraft = false;
    m_pressed = false;
    pushUndo(before);
    update();
    emit stateChanged();
}

bool AnnotationView::addObjectForTest(const Annotation::Object &obj)
{
    if (m_base.isNull())
        return false;
    Annotation::Object o = obj;
    if (o.id <= 0)
        o.id = m_nextId++;
    else
        m_nextId = std::max(m_nextId, o.id + 1);
    if (!Annotation::validObject(o))
        return false;
    const Snapshot before{m_objects};
    m_objects.append(o);
    pushUndo(before);
    update();
    emit stateChanged();
    return true;
}

// ============================ 文字内联输入 ============================

void AnnotationView::beginTextEdit(const QPointF &imagePos, int existingId)
{
    if (m_base.isNull() || !m_textEdit)
        return;
    if (m_editing)
        commitPendingText();
    const Annotation::Object *existing = existingId >= 0 ? findById(existingId) : nullptr;
    m_editing = true;
    m_editExistingId = existing ? existingId : -1;
    m_editImagePos = existing ? existing->textPos : imagePos;

    const QColor color = existing ? existing->color : m_color;
    const bool bold = existing ? existing->bold : m_textBold;
    const bool plate = existing ? existing->plate : m_textPlate;
    const double fontPx = existing ? existing->fontSize * viewScale() : m_textSize;

    QFont f;
    f.setFamily(QStringLiteral("Microsoft YaHei"));
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(std::max(8, qRound(fontPx)));
    f.setBold(bold);
    m_textEdit->setFont(f);

    const QString bg = plate ? (isLightColor(color) ? QStringLiteral("rgba(14,17,23,0.74)")
                                                    : QStringLiteral("rgba(255,255,255,0.90)"))
                             : QStringLiteral("transparent");
    m_textEdit->setStyleSheet(QStringLiteral(
        "QPlainTextEdit#annotationTextEdit { background: %1; color: %2; border: 1.5px dashed #4C8DF6;"
        " border-radius: 6px; padding: 1px 5px; selection-background-color: #4C8DF6; }")
        .arg(bg, color.name()));

    m_textEdit->setPlainText(existing ? existing->text : QString());
    const QPointF wp = imageToWidget(m_editImagePos);
    m_textEdit->move(qRound(wp.x()) - 2, qRound(wp.y()) - 3);
    adjustTextEditorSize();
    m_textEdit->show();
    m_textEdit->raise();
    m_textEdit->setFocus(Qt::MouseFocusReason);
    if (existing)
        m_textEdit->selectAll();
    update();
    emit stateChanged();
}

void AnnotationView::adjustTextEditorSize()
{
    if (!m_textEdit)
        return;
    const QFontMetrics fm(m_textEdit->font());
    const QStringList lines = m_textEdit->toPlainText().split(QLatin1Char('\n'));
    int maxW = 60;
    for (const QString &ln : lines) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 11, 0)
        maxW = std::max(maxW, fm.horizontalAdvance(ln));
#else
        maxW = std::max(maxW, fm.width(ln));
#endif
    }
    const int count = std::max(1, static_cast<int>(lines.size()));
    const int w = std::min(460, std::max(84, maxW + 30));
    const int h = std::max(fm.height() + 8, count * fm.lineSpacing() + 10);
    m_textEdit->resize(w, h);
}

void AnnotationView::endTextEditUi()
{
    m_editing = false;
    m_editExistingId = -1;
    if (m_textEdit) {
        m_textEdit->hide();
        m_textEdit->clear();
    }
}

bool AnnotationView::commitPendingText()
{
    if (!m_editing)
        return false;
    const bool wasNew = m_editExistingId < 0;
    const int existingId = m_editExistingId;
    const QPointF anchor = m_editImagePos;
    QString text = m_textEdit ? m_textEdit->toPlainText() : QString();
    while (text.endsWith(QLatin1Char('\n')))
        text.chop(1);
    text = text.trimmed();
    endTextEditUi();

    bool changed = false;
    if (!text.isEmpty() && !m_base.isNull()) {
        if (!wasNew) {
            Annotation::Object *o = nullptr;
            for (Annotation::Object &cand : m_objects) {
                if (cand.id == existingId && cand.tool == Annotation::Tool::Text) {
                    o = &cand;
                    break;
                }
            }
            if (o && o->text != text) {
                const Snapshot before{m_objects};
                for (Annotation::Object &cand : m_objects) {
                    if (cand.id == existingId)
                        cand.text = text;
                }
                pushUndo(before);
                changed = true;
            }
        } else {
            Annotation::Object o;
            o.id = m_nextId++;
            o.tool = Annotation::Tool::Text;
            o.color = m_color;
            o.text = text;
            o.textPos = anchor;
            o.fontSize = m_textSize / std::max(1e-6, viewScale());
            o.bold = m_textBold;
            o.plate = m_textPlate;
            const Snapshot before{m_objects};
            m_objects.append(o);
            m_selectedId = o.id;
            m_tool = Annotation::Tool::Select;
            pushUndo(before);
            changed = true;
        }
    }
    updateCursor();
    update();
    emit stateChanged();
    return changed;
}

void AnnotationView::cancelPendingText()
{
    if (!m_editing)
        return;
    endTextEditUi();
    update();
    emit stateChanged();
}

// ============================ 绘制 ============================

void AnnotationView::ensureBaseCache(const QSize &target)
{
    if (m_base.isNull() || target.isEmpty())
        return;
    if (!m_baseCache.isNull() && m_baseCache.size() == target)
        return;
    m_baseCache = m_base.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

void AnnotationView::drawSelectionOverlay(QPainter &p)
{
    const QRectF box = selectionBox();
    if (!box.isValid())
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    QPen dash(QColor(theme::Accent), 1.6, Qt::DashLine);
    dash.setDashPattern({5, 4});
    p.setPen(dash);
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(box, 4, 4);

    p.setPen(QPen(QColor(theme::Accent), 2));
    p.setBrush(Qt::white);
    const QPointF corners[4] = {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()};
    for (const QPointF &c : corners)
        p.drawRoundedRect(QRectF(c.x() - 4.5, c.y() - 4.5, 9, 9), 2, 2);

    const QPointF dc(box.right() + 12.0, box.top() - 12.0);
    p.setPen(QPen(Qt::white, 2));
    p.setBrush(QColor(theme::Err));
    p.drawEllipse(dc, 10, 10);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(dc + QPointF(-3.2, -3.2), dc + QPointF(3.2, 3.2));
    p.drawLine(dc + QPointF(3.2, -3.2), dc + QPointF(-3.2, 3.2));
    p.restore();
}

void AnnotationView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(theme::BgCanvas));
    if (m_base.isNull()) {
        p.setPen(QColor(theme::Text3));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("请先打开图片"));
        return;
    }

    const QRectF ir = imageRect();
    ensureBaseCache(ir.size().toSize());
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(ir, m_baseCache);

    // 对象层：映射到图像坐标系绘制
    p.save();
    p.setClipRect(ir);
    p.translate(ir.topLeft());
    p.scale(viewScale(), viewScale());
    p.setRenderHint(QPainter::Antialiasing, true);
    for (const Annotation::Object &o : m_objects) {
        if (m_editing && o.id == m_editExistingId)
            continue;
        Annotation::paintObject(p, o);
    }
    if (m_hasDraft)
        Annotation::paintObject(p, m_draft);
    p.restore();

    // 图像外框
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(theme::Border), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(ir.adjusted(-0.5, -0.5, 0.5, 0.5));

    if (m_selectedId >= 0 && !m_hasDraft && m_drag.mode != DragMode::Erase)
        drawSelectionOverlay(p);

    // 橡皮擦光标圈
    if (m_tool == Annotation::Tool::Eraser && m_hoverInside) {
        const double r = m_eraserSize / 2.0;
        p.setBrush(QColor(255, 255, 255, 28));
        QPen pen(QColor(255, 255, 255, 230), 1.4, Qt::DashLine);
        pen.setDashPattern({4, 3});
        p.setPen(pen);
        p.drawEllipse(m_hoverPos, r, r);
    }
}

void AnnotationView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_baseCache.size() != imageRect().size().toSize())
        m_baseCache = QImage();
    update();
}

void AnnotationView::leaveEvent(QEvent *event)
{
    m_hoverInside = false;
    update();
    QWidget::leaveEvent(event);
}

// ============================ 鼠标交互 ============================

void AnnotationView::mousePressEvent(QMouseEvent *event)
{
    if (m_base.isNull() || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    if (m_editing)
        commitPendingText();
    const QRectF ir = imageRect();
    if (!ir.contains(event->pos())) {
        if (m_selectedId >= 0) {
            m_selectedId = -1;
            update();
            emit stateChanged();
        }
        return;
    }

    const QPointF wp = event->pos();
    const QPointF ip = widgetToImage(wp);
    const double scale = std::max(1e-6, viewScale());

    if (m_tool == Annotation::Tool::Select) {
        if (m_selectedId >= 0) {
            const int h = handleAt(wp);
            if (h == 4) {
                deleteSelected();
                return;
            }
            if (h >= 0) {
                const Annotation::Object *sel = selectedObject();
                if (sel) {
                    m_drag = DragState();
                    m_drag.mode = DragMode::Scale;
                    m_drag.id = m_selectedId;
                    m_drag.handle = h;
                    m_drag.startImage = ip;
                    m_drag.orig = *sel;
                    m_drag.origBox = Annotation::visualBBox(*sel);
                    m_drag.before = Snapshot{m_objects};
                    setCursor(h == 0 || h == 3 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
                    return;
                }
            }
        }
        const int id = hitTestAt(ip);
        if (id >= 0) {
            m_selectedId = id;
            const Annotation::Object *sel = selectedObject();
            m_drag = DragState();
            m_drag.mode = DragMode::Move;
            m_drag.id = id;
            m_drag.startImage = ip;
            if (sel) {
                m_drag.orig = *sel;
                m_drag.origBox = Annotation::visualBBox(*sel);
            }
            m_drag.before = Snapshot{m_objects};
            update();
            emit stateChanged();
        } else if (m_selectedId >= 0) {
            m_selectedId = -1;
            update();
            emit stateChanged();
        }
        return;
    }

    if (m_tool == Annotation::Tool::Eraser) {
        m_selectedId = -1;
        m_hasDraft = false;
        m_draft = Annotation::Object();
        m_drag = DragState();
        m_drag.mode = DragMode::Erase;
        m_drag.before = Snapshot{m_objects};
        m_hoverPos = wp;
        m_hoverInside = true;
        const double radius = m_eraserSize / 2.0 / scale;
        if (Annotation::eraseAt(m_objects, ip, radius, &m_nextId, &m_selectedId))
            m_drag.changed = true;
        update();
        emit stateChanged();
        return;
    }

    if (m_tool == Annotation::Tool::Text) {
        beginTextEdit(ip, -1);
        return;
    }

    // 绘制工具：建立草稿
    m_selectedId = -1;
    m_drag = DragState();
    m_drawBefore = Snapshot{m_objects};
    m_draft = Annotation::Object();
    m_draft.id = m_nextId++;
    m_draft.tool = m_tool;
    m_draft.color = m_color;
    m_draft.width = std::max(1, m_widthByTool.value(static_cast<int>(m_tool), 4)) / scale;
    m_draft.fill = m_fill;
    if (Annotation::isStrokeTool(m_tool)) {
        m_draft.points.append(ip);
    } else if (m_tool == Annotation::Tool::Line || m_tool == Annotation::Tool::Arrow) {
        m_draft.p1 = m_draft.p2 = ip;
    } else {
        m_draft.rect = QRectF(ip, QSizeF(0, 0));
    }
    m_draftStart = ip;
    m_hasDraft = true;
    m_pressed = true;
    update();
    emit stateChanged();
}

void AnnotationView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_base.isNull())
        return;
    m_hoverPos = event->pos();
    m_hoverInside = imageRect().contains(m_hoverPos);
    const QPointF ip = widgetToImage(m_hoverPos);
    const double scale = std::max(1e-6, viewScale());

    if (m_drag.mode == DragMode::Move) {
        const QPointF delta = ip - m_drag.startImage;
        if (!m_drag.changed && std::hypot(delta.x(), delta.y()) > 2.0 / scale)
            m_drag.changed = true;
        if (m_drag.changed) {
            Annotation::Object moved = m_drag.orig;
            Annotation::translateObject(moved, delta);
            if (Annotation::Object *sel = findById(m_selectedId))
                *sel = moved;
            update();
        }
        return;
    }

    if (m_drag.mode == DragMode::Scale) {
        const QRectF ob = m_drag.origBox;
        if (!ob.isValid())
            return;
        QPointF anchor;
        switch (m_drag.handle) {
        case 0: anchor = ob.bottomRight(); break;
        case 1: anchor = ob.bottomLeft(); break;
        case 2: anchor = ob.topRight(); break;
        default: anchor = ob.topLeft(); break;
        }
        QPointF cur = ip;
        if (hasModifier(event, Qt::ShiftModifier)) {
            const double s = std::max(std::fabs(cur.x() - anchor.x()), std::fabs(cur.y() - anchor.y()));
            cur.setX(anchor.x() + (cur.x() >= anchor.x() ? s : -s));
            cur.setY(anchor.y() + (cur.y() >= anchor.y() ? s : -s));
        }
        const double minS = 12.0 / scale;
        if (std::fabs(cur.x() - anchor.x()) < minS)
            cur.setX(anchor.x() + (cur.x() >= anchor.x() ? minS : -minS));
        if (std::fabs(cur.y() - anchor.y()) < minS)
            cur.setY(anchor.y() + (cur.y() >= anchor.y() ? minS : -minS));
        const QRectF nb(QPointF(std::min(anchor.x(), cur.x()), std::min(anchor.y(), cur.y())),
                        QPointF(std::max(anchor.x(), cur.x()), std::max(anchor.y(), cur.y())));
        if (std::fabs(nb.x() - ob.x()) < 0.3 && std::fabs(nb.y() - ob.y()) < 0.3
            && std::fabs(nb.width() - ob.width()) < 0.3 && std::fabs(nb.height() - ob.height()) < 0.3)
            return;
        Annotation::Object scaled = m_drag.orig;
        Annotation::scaleObject(scaled, ob, nb);
        if (Annotation::Object *sel = findById(m_selectedId))
            *sel = scaled;
        m_drag.changed = true;
        update();
        return;
    }

    if (m_drag.mode == DragMode::Erase) {
        const double radius = m_eraserSize / 2.0 / scale;
        if (Annotation::eraseAt(m_objects, ip, radius, &m_nextId, &m_selectedId))
            m_drag.changed = true;
        update();
        return;
    }

    if (m_pressed && m_hasDraft) {
        const bool shift = hasModifier(event, Qt::ShiftModifier);
        if (Annotation::isStrokeTool(m_draft.tool)) {
            const QPointF last = m_draft.points.last();
            if (std::hypot(ip.x() - last.x(), ip.y() - last.y()) > 1.5 / scale)
                m_draft.points.append(ip);
        } else if (m_draft.tool == Annotation::Tool::Line || m_draft.tool == Annotation::Tool::Arrow) {
            QPointF d = ip - m_draftStart;
            if (shift) {
                const double len = std::hypot(d.x(), d.y());
                const double ang = std::round(std::atan2(d.y(), d.x()) / (kPi / 4.0)) * (kPi / 4.0);
                d = QPointF(std::cos(ang) * len, std::sin(ang) * len);
            }
            m_draft.p2 = m_draftStart + d;
        } else {
            QPointF d = ip - m_draftStart;
            if (shift) {
                const double s = std::max(std::fabs(d.x()), std::fabs(d.y()));
                d.setX((d.x() >= 0 ? 1.0 : -1.0) * s);
                d.setY((d.y() >= 0 ? 1.0 : -1.0) * s);
            }
            m_draft.rect = QRectF(m_draftStart, m_draftStart + d).normalized();
        }
        update();
        return;
    }

    if (m_tool == Annotation::Tool::Eraser) {
        update();
        return;
    }
    if (m_tool == Annotation::Tool::Select) {
        const int h = handleAt(m_hoverPos);
        if (h == 4)
            setCursor(Qt::PointingHandCursor);
        else if (h == 0 || h == 3)
            setCursor(Qt::SizeFDiagCursor);
        else if (h == 1 || h == 2)
            setCursor(Qt::SizeBDiagCursor);
        else
            setCursor(Qt::ArrowCursor);
    } else {
        updateCursor();
    }
}

void AnnotationView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    if (m_drag.mode == DragMode::Move || m_drag.mode == DragMode::Scale) {
        const Snapshot before = m_drag.before;
        const bool changed = m_drag.changed;
        m_drag = DragState();
        if (changed)
            pushUndo(before);
        update();
        emit stateChanged();
        return;
    }

    if (m_drag.mode == DragMode::Erase) {
        const Snapshot before = m_drag.before;
        const bool changed = m_drag.changed;
        m_drag = DragState();
        if (changed)
            pushUndo(before);
        update();
        emit stateChanged();
        return;
    }

    if (m_pressed) {
        m_pressed = false;
        const Snapshot before = m_drawBefore;
        const bool ok = m_hasDraft && Annotation::validObject(m_draft);
        if (ok) {
            m_objects.append(m_draft);
            pushUndo(before);
        }
        m_draft = Annotation::Object();
        m_hasDraft = false;
        update();
        emit stateChanged();
    }
}

void AnnotationView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_base.isNull()) {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }
    if (m_tool == Annotation::Tool::Select && event->button() == Qt::LeftButton) {
        const QPointF ip = widgetToImage(event->pos());
        const int id = hitTestAt(ip);
        if (id >= 0) {
            const Annotation::Object *o = findById(id);
            if (o && o->tool == Annotation::Tool::Text) {
                m_selectedId = id;
                beginTextEdit(o->textPos, id);
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void AnnotationView::keyPressEvent(QKeyEvent *event)
{
    if (m_editing) {
        QWidget::keyPressEvent(event);
        return;
    }
    const bool ctrl = event->modifiers().testFlag(Qt::ControlModifier)
                      || event->modifiers().testFlag(Qt::MetaModifier);
    const int key = event->key();
    if (ctrl && key == Qt::Key_Z) {
        if (event->modifiers().testFlag(Qt::ShiftModifier))
            redo();
        else
            undo();
        event->accept();
        return;
    }
    if (ctrl && key == Qt::Key_Y) {
        redo();
        event->accept();
        return;
    }
    if (ctrl) {
        QWidget::keyPressEvent(event);
        return;
    }
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
        if (m_selectedId >= 0)
            deleteSelected();
        event->accept();
        return;
    }
    if (key == Qt::Key_Escape) {
        if (m_hasDraft || m_pressed) {
            m_hasDraft = false;
            m_pressed = false;
            m_draft = Annotation::Object();
            update();
        } else if (m_selectedId >= 0) {
            m_selectedId = -1;
            update();
            emit stateChanged();
        }
        event->accept();
        return;
    }
    switch (key) {
    case Qt::Key_V: setTool(Annotation::Tool::Select); break;
    case Qt::Key_B: setTool(Annotation::Tool::Brush); break;
    case Qt::Key_H: setTool(Annotation::Tool::Highlight); break;
    case Qt::Key_E: setTool(Annotation::Tool::Eraser); break;
    case Qt::Key_L: setTool(Annotation::Tool::Line); break;
    case Qt::Key_A: setTool(Annotation::Tool::Arrow); break;
    case Qt::Key_R: setTool(Annotation::Tool::Rect); break;
    case Qt::Key_O: setTool(Annotation::Tool::Ellipse); break;
    case Qt::Key_T: setTool(Annotation::Tool::Text); break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

bool AnnotationView::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_textEdit) {
        if (event->type() == QEvent::KeyPress) {
            QKeyEvent *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Escape) {
                cancelPendingText();
                return true;
            }
            if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
                && !ke->modifiers().testFlag(Qt::ShiftModifier)) {
                commitPendingText();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            if (m_editing) {
                QTimer::singleShot(0, this, [this] {
                    if (m_editing)
                        commitPendingText();
                });
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}

void AnnotationView::updateCursor()
{
    if (m_base.isNull()) {
        setCursor(Qt::ArrowCursor);
        return;
    }
    switch (m_tool) {
    case Annotation::Tool::Select:    setCursor(Qt::ArrowCursor); break;
    case Annotation::Tool::Text:      setCursor(Qt::IBeamCursor); break;
    case Annotation::Tool::Eraser:    setCursor(Qt::BlankCursor); break;
    default:                          setCursor(Qt::CrossCursor); break;
    }
}
