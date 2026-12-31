/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "localviews.h"
#include "theme.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

namespace {

constexpr int kMaxWorkingSide = 1200;

QImage makeWorkingImage(const QImage &image, QSize *fullSize = nullptr)
{
    QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    if (fullSize)
        *fullSize = argb.size();
    if (argb.width() <= kMaxWorkingSide && argb.height() <= kMaxWorkingSide)
        return argb;
    return argb.scaled(kMaxWorkingSide, kMaxWorkingSide, Qt::KeepAspectRatio,
                       Qt::SmoothTransformation);
}

QRectF fittedRect(const QSize &imageSize, const QSize &widgetSize, double margin)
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

void paintSoftDab(QImage &mask, const QPointF &center, double radius,
                  double hardness, bool erase)
{
    if (mask.isNull() || radius < 0.4)
        return;
    QPainter p(&mask);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    QRadialGradient grad(center, radius);
    const double inner = std::max(0.0, std::min(0.95, hardness));
    grad.setColorAt(0.0, QColor(255, 255, 255, 255));
    if (inner > 0.01)
        grad.setColorAt(inner, QColor(255, 255, 255, 255));
    grad.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setBrush(QBrush(grad));
    if (erase)
        p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.drawEllipse(center, radius, radius);
}

bool maskHasInk(const QImage &gray)
{
    if (gray.isNull())
        return false;
    for (int y = 0; y < gray.height(); ++y) {
        const uchar *line = gray.constScanLine(y);
        for (int x = 0; x < gray.width(); ++x)
            if (line[x] > 0)
                return true;
    }
    return false;
}

void drawHintPill(QPainter &p, const QWidget *widget, const QString &text)
{
    QFont font = p.font();
    font.setPointSizeF(9.5);
    p.setFont(font);
    const QFontMetrics fm(font);
    const QRect textRect = fm.boundingRect(text);
    const int padX = 12, padY = 6;
    const double w = textRect.width() + padX * 2;
    const double h = textRect.height() + padY * 2;
    QRectF pill((widget->width() - w) / 2.0, widget->height() - h - 14, w, h);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(18, 20, 25, 205));
    p.drawRoundedRect(pill, h / 2.0, h / 2.0);
    p.setPen(QColor(210, 216, 228));
    p.drawText(pill, Qt::AlignCenter, text);
}

} // namespace

// ============================ LocalAdjustView ============================

LocalAdjustView::LocalAdjustView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setBackgroundRole(QPalette::NoRole);
}

void LocalAdjustView::setImage(const QImage &image)
{
    m_base = makeWorkingImage(image);
    m_brushMask = QImage(m_base.size(), QImage::Format_ARGB32_Premultiplied);
    m_brushMask.fill(Qt::transparent);
    m_hasLinear = false;
    m_hasRadial = false;
    m_painting = false;
    m_draggingLinear = false;
    m_draggingRadial = false;
    markMaskDirty();
    update();
}

void LocalAdjustView::markMaskDirty()
{
    m_maskDirty = true;
    m_overlayDirty = true;
    m_compositeDirty = true;
}

void LocalAdjustView::setTool(LocalMaskTool tool)
{
    if (m_tool == tool)
        return;
    m_tool = tool;
    m_painting = false;
    m_draggingLinear = false;
    m_draggingRadial = false;
    markMaskDirty();
    update();
}

void LocalAdjustView::setEffect(LocalEdit::LocalEffect effect)
{
    if (m_effect == effect)
        return;
    m_effect = effect;
    m_compositeDirty = true;
    update();
}

void LocalAdjustView::setStrength(int strength)
{
    const int s = std::max(0, std::min(100, strength));
    if (m_strength == s)
        return;
    m_strength = s;
    m_compositeDirty = true;
    update();
}

void LocalAdjustView::setBrushSize(int px)
{
    m_brushSize = std::max(4, std::min(400, px));
    update();
}

void LocalAdjustView::setBrushFeather(int percent)
{
    m_brushFeather = std::max(0, std::min(100, percent));
    markMaskDirty(); // 径向渐变也使用该羽化值
    update();
}

void LocalAdjustView::setBrushErase(bool erase)
{
    m_brushErase = erase;
}

void LocalAdjustView::setInvert(bool invert)
{
    if (m_invert == invert)
        return;
    m_invert = invert;
    markMaskDirty();
    update();
}

void LocalAdjustView::clearMask()
{
    if (m_brushMask.isNull())
        return;
    m_brushMask.fill(Qt::transparent);
    m_hasLinear = false;
    m_hasRadial = false;
    markMaskDirty();
    emit maskChanged();
    update();
}

void LocalAdjustView::setLinearGradient(const QPointF &startN, const QPointF &endN)
{
    m_linearStart = startN;
    m_linearEnd = endN;
    m_hasLinear = true;
    markMaskDirty();
    emit maskChanged();
    update();
}

void LocalAdjustView::setRadialArea(const QRectF &rectN)
{
    m_radialRect = rectN;
    m_hasRadial = true;
    markMaskDirty();
    emit maskChanged();
    update();
}

QRectF LocalAdjustView::imageRect() const
{
    return fittedRect(m_base.size(), size(), 18);
}

QPointF LocalAdjustView::toNormalized(const QPointF &widgetPos) const
{
    const QRectF ir = imageRect();
    if (ir.isEmpty())
        return QPointF();
    return QPointF(std::clamp((widgetPos.x() - ir.left()) / ir.width(), 0.0, 1.0),
                   std::clamp((widgetPos.y() - ir.top()) / ir.height(), 0.0, 1.0));
}

void LocalAdjustView::ensureMaskCache() const
{
    if (!m_maskDirty)
        return;
    QImage gray(m_base.size(), QImage::Format_Grayscale8);
    gray.fill(0);
    bool any = false;
    if (m_tool == LocalMaskTool::Brush) {
        if (!m_brushMask.isNull()) {
            gray = LocalEdit::alphaToMask(m_brushMask);
            any = maskHasInk(gray);
        }
    } else if (m_tool == LocalMaskTool::Linear && m_hasLinear) {
        gray = LocalEdit::linearMask(m_base.size(), m_linearStart, m_linearEnd);
        any = true;
    } else if (m_tool == LocalMaskTool::Radial && m_hasRadial) {
        gray = LocalEdit::radialMask(m_base.size(), m_radialRect, m_brushFeather);
        any = true;
    }
    if (m_invert && any)
        gray = LocalEdit::invertMask(gray);
    m_maskCache = gray;
    m_maskHasContent = any;
    m_maskDirty = false;
    m_overlayDirty = true;
    m_compositeDirty = true;
}

void LocalAdjustView::ensureCaches() const
{
    ensureMaskCache();
    if (m_overlayDirty) {
        QImage overlay(m_base.size(), QImage::Format_ARGB32);
        overlay.fill(Qt::transparent);
        const int w = m_base.width();
        const int h = m_base.height();
        for (int y = 0; y < h; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(overlay.scanLine(y));
            const uchar *mline = m_maskCache.constScanLine(y);
            for (int x = 0; x < w; ++x) {
                if (mline[x] == 0)
                    continue;
                line[x] = qRgba(76, 141, 246, static_cast<int>(mline[x] * 0.30));
            }
        }
        m_overlayCache = overlay;
        m_overlayDirty = false;
    }
    if (m_compositeDirty) {
        if (m_base.isNull() || !m_maskHasContent) {
            m_compositeCache = m_base;
        } else {
            QImage fx = LocalEdit::effectLayer(m_base, m_effect, m_strength);
            m_compositeCache = LocalEdit::blendMasked(m_base, fx, m_maskCache, m_strength);
        }
        m_compositeDirty = false;
    }
}

bool LocalAdjustView::hasMaskContent() const
{
    ensureMaskCache();
    return m_maskHasContent;
}

QImage LocalAdjustView::compositePreview() const
{
    ensureCaches();
    return m_compositeCache;
}

QImage LocalAdjustView::maskForSize(const QSize &size) const
{
    ensureMaskCache();
    if (size == m_base.size())
        return m_maskCache;
    return LocalEdit::scaleMask(m_maskCache, size);
}

void LocalAdjustView::paintDab(const QPointF &workingPx, bool erase)
{
    const double hardness = 0.85 * (1.0 - m_brushFeather / 100.0);
    paintSoftDab(m_brushMask, workingPx, m_brushSize / 2.0, hardness, erase);
}

void LocalAdjustView::paintBrushAt(const QPointF &normalized)
{
    if (m_base.isNull())
        return;
    const QPointF p(normalized.x() * m_base.width(), normalized.y() * m_base.height());
    paintDab(p, m_brushErase);
    markMaskDirty();
    emit maskChanged();
    update();
}

void LocalAdjustView::drawBrushCursor(QPainter &p) const
{
    if (!m_hoverValid || m_tool != LocalMaskTool::Brush || m_base.isNull())
        return;
    const QRectF ir = imageRect();
    const double s = ir.width() / m_base.width();
    const double r = std::max(2.0, m_brushSize / 2.0 * s);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 220), 1.2));
    p.drawEllipse(m_hoverWidgetPos, r, r);
    p.setPen(QPen(QColor(0, 0, 0, 140), 1.0));
    p.drawEllipse(m_hoverWidgetPos, r + 1.0, r + 1.0);
}

void LocalAdjustView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(theme::BgCanvas));
    if (m_base.isNull()) {
        p.setPen(QColor(theme::Text3));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("请先打开图片"));
        return;
    }
    ensureCaches();
    const QRectF ir = imageRect();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(ir, m_compositeCache);
    if (m_maskHasContent)
        p.drawImage(ir, m_overlayCache);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(theme::Border), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(ir.adjusted(-0.5, -0.5, 0.5, 0.5));

    auto toView = [&](const QPointF &n) {
        return QPointF(ir.left() + n.x() * ir.width(), ir.top() + n.y() * ir.height());
    };

    if (m_tool == LocalMaskTool::Linear && m_hasLinear) {
        const QPointF a = toView(m_linearStart);
        const QPointF b = toView(m_linearEnd);
        p.setPen(QPen(QColor(0, 0, 0, 150), 4.0));
        p.drawLine(a, b);
        p.setPen(QPen(QColor(theme::Accent), 2.0));
        p.drawLine(a, b);
        // 起点空心、终点实心
        p.setBrush(QColor(20, 22, 28));
        p.setPen(QPen(Qt::white, 1.6));
        p.drawEllipse(a, 6, 6);
        p.setBrush(Qt::white);
        p.drawEllipse(b, 6, 6);
        // 中点垂直短刻度，提示过渡方向
        const QPointF mid = (a + b) / 2.0;
        const QPointF d = b - a;
        const double len = std::hypot(d.x(), d.y());
        if (len > 1.0) {
            const QPointF n(-d.y() / len, d.x() / len);
            p.setPen(QPen(QColor(255, 255, 255, 180), 1.4));
            p.drawLine(mid - n * 9.0, mid + n * 9.0);
        }
    } else if (m_tool == LocalMaskTool::Radial && m_hasRadial) {
        const QRectF vr(ir.left() + m_radialRect.x() * ir.width(),
                        ir.top() + m_radialRect.y() * ir.height(),
                        m_radialRect.width() * ir.width(),
                        m_radialRect.height() * ir.height());
        p.setPen(QPen(QColor(theme::Accent), 1.8, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(vr);
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(QColor(theme::Accent));
        p.drawEllipse(vr.center(), 5, 5);
    }

    drawBrushCursor(p);

    if (!m_maskHasContent) {
        QString hint;
        switch (m_tool) {
        case LocalMaskTool::Brush:
            hint = QStringLiteral("用画笔在图片上涂抹要调整的区域");
            break;
        case LocalMaskTool::Linear:
            hint = QStringLiteral("在图片上拖拽绘制线性渐变：起点 0%% 过渡到终点 100%%");
            break;
        case LocalMaskTool::Radial:
            hint = QStringLiteral("在图片上拖拽框选椭圆区域，中心完全生效、边缘柔化过渡");
            break;
        }
        drawHintPill(p, this, hint);
    }
}

void LocalAdjustView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_base.isNull()
        || !imageRect().contains(event->pos())) {
        return;
    }
    const QPointF n = toNormalized(event->pos());
    if (m_tool == LocalMaskTool::Brush) {
        m_painting = true;
        m_lastPaintN = n;
        paintBrushAt(n);
    } else if (m_tool == LocalMaskTool::Linear) {
        m_draggingLinear = true;
        m_linearStart = m_linearEnd = n;
        m_hasLinear = true;
        markMaskDirty();
        emit maskChanged();
        update();
    } else {
        m_draggingRadial = true;
        m_radialAnchor = n;
        m_radialRect = QRectF(n, QSizeF(0, 0));
        m_hasRadial = true;
        markMaskDirty();
        emit maskChanged();
        update();
    }
    event->accept();
}

void LocalAdjustView::mouseMoveEvent(QMouseEvent *event)
{
    m_hoverValid = true;
    m_hoverWidgetPos = event->pos();
    if (m_base.isNull()) {
        update();
        return;
    }
    const QPointF n = toNormalized(event->pos());
    if (m_painting) {
        const QPointF a(m_lastPaintN.x() * m_base.width(), m_lastPaintN.y() * m_base.height());
        const QPointF b(n.x() * m_base.width(), n.y() * m_base.height());
        const double dist = std::hypot(b.x() - a.x(), b.y() - a.y());
        const double step = std::max(1.0, m_brushSize / 2.0 * 0.22);
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / step)));
        for (int i = 1; i <= steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            paintDab(a + (b - a) * t, m_brushErase);
        }
        m_lastPaintN = n;
        markMaskDirty();
        emit maskChanged();
        update();
    } else if (m_draggingLinear) {
        m_linearEnd = n;
        m_hasLinear = true;
        markMaskDirty();
        emit maskChanged();
        update();
    } else if (m_draggingRadial) {
        m_radialRect = QRectF(QPointF(std::min(m_radialAnchor.x(), n.x()),
                                      std::min(m_radialAnchor.y(), n.y())),
                              QSizeF(std::abs(n.x() - m_radialAnchor.x()),
                                     std::abs(n.y() - m_radialAnchor.y())));
        m_hasRadial = true;
        markMaskDirty();
        emit maskChanged();
        update();
    } else {
        update();
    }
    event->accept();
}

void LocalAdjustView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    if (m_draggingLinear) {
        m_draggingLinear = false;
        if (std::hypot(m_linearEnd.x() - m_linearStart.x(), m_linearEnd.y() - m_linearStart.y()) < 0.008) {
            m_hasLinear = false;
            markMaskDirty();
            emit maskChanged();
        }
    }
    if (m_draggingRadial) {
        m_draggingRadial = false;
        if (m_radialRect.width() < 0.01 || m_radialRect.height() < 0.01) {
            m_hasRadial = false;
            markMaskDirty();
            emit maskChanged();
        }
    }
    m_painting = false;
    update();
    event->accept();
}

void LocalAdjustView::leaveEvent(QEvent *event)
{
    m_hoverValid = false;
    update();
    QWidget::leaveEvent(event);
}

// ============================ RepairView ============================

RepairView::RepairView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setBackgroundRole(QPalette::NoRole);
}

void RepairView::setImage(const QImage &image)
{
    m_base = makeWorkingImage(image);
    m_mask = QImage(m_base.size(), QImage::Format_ARGB32_Premultiplied);
    m_mask.fill(Qt::transparent);
    m_overlayCache = QImage();
    m_overlayDirty = true;
    m_painting = false;
    update();
}

QRectF RepairView::imageRect() const
{
    return fittedRect(m_base.size(), size(), 18);
}

QPointF RepairView::toNormalized(const QPointF &widgetPos) const
{
    const QRectF ir = imageRect();
    if (ir.isEmpty())
        return QPointF();
    return QPointF(std::clamp((widgetPos.x() - ir.left()) / ir.width(), 0.0, 1.0),
                   std::clamp((widgetPos.y() - ir.top()) / ir.height(), 0.0, 1.0));
}

void RepairView::setBrushSize(int px)
{
    m_brushSize = std::max(4, std::min(400, px));
    update();
}

void RepairView::clearMask()
{
    if (m_mask.isNull())
        return;
    m_mask.fill(Qt::transparent);
    m_overlayDirty = true;
    emit maskChanged();
    update();
}

void RepairView::paintDab(const QPointF &workingPx)
{
    paintSoftDab(m_mask, workingPx, m_brushSize / 2.0, 0.65, false);
}

void RepairView::paintBrushAt(const QPointF &normalized)
{
    if (m_base.isNull())
        return;
    paintDab(QPointF(normalized.x() * m_base.width(), normalized.y() * m_base.height()));
    m_overlayDirty = true;
    emit maskChanged();
    update();
}

bool RepairView::hasMaskContent() const
{
    if (m_mask.isNull())
        return false;
    const QImage gray = LocalEdit::alphaToMask(m_mask);
    return maskHasInk(gray);
}

QImage RepairView::maskForSize(const QSize &size) const
{
    if (m_mask.isNull())
        return QImage();
    QImage gray = LocalEdit::alphaToMask(m_mask);
    if (gray.size() != size)
        gray = LocalEdit::scaleMask(gray, size);
    return gray;
}

void RepairView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(theme::BgCanvas));
    if (m_base.isNull()) {
        p.setPen(QColor(theme::Text3));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("请先打开图片"));
        return;
    }
    const QRectF ir = imageRect();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(ir, m_base);

    if (m_overlayDirty) {
        QImage overlay(m_base.size(), QImage::Format_ARGB32);
        overlay.fill(Qt::transparent);
        const QImage gray = LocalEdit::alphaToMask(m_mask);
        for (int y = 0; y < gray.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(overlay.scanLine(y));
            const uchar *gline = gray.constScanLine(y);
            for (int x = 0; x < gray.width(); ++x) {
                if (gline[x] == 0)
                    continue;
                line[x] = qRgba(238, 72, 62, static_cast<int>(gline[x] * 0.42));
            }
        }
        m_overlayCache = overlay;
        m_overlayDirty = false;
    }
    p.drawImage(ir, m_overlayCache);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(theme::Border), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(ir.adjusted(-0.5, -0.5, 0.5, 0.5));

    if (m_hoverValid && ir.contains(m_hoverWidgetPos)) {
        const double s = ir.width() / m_base.width();
        const double r = std::max(2.0, m_brushSize / 2.0 * s);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 220), 1.2));
        p.drawEllipse(m_hoverWidgetPos, r, r);
    }
    if (!hasMaskContent())
        drawHintPill(p, this, QStringLiteral("用画笔涂抹要消除的物体、水印或污点"));
}

void RepairView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_base.isNull()
        || !imageRect().contains(event->pos())) {
        return;
    }
    m_painting = true;
    m_lastPaintN = toNormalized(event->pos());
    paintBrushAt(m_lastPaintN);
    event->accept();
}

void RepairView::mouseMoveEvent(QMouseEvent *event)
{
    m_hoverValid = true;
    m_hoverWidgetPos = event->pos();
    if (m_painting && !m_base.isNull()) {
        const QPointF n = toNormalized(event->pos());
        const QPointF a(m_lastPaintN.x() * m_base.width(), m_lastPaintN.y() * m_base.height());
        const QPointF b(n.x() * m_base.width(), n.y() * m_base.height());
        const double dist = std::hypot(b.x() - a.x(), b.y() - a.y());
        const double step = std::max(1.0, m_brushSize / 2.0 * 0.22);
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / step)));
        for (int i = 1; i <= steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            paintDab(a + (b - a) * t);
        }
        m_lastPaintN = n;
        m_overlayDirty = true;
        emit maskChanged();
    }
    update();
    event->accept();
}

void RepairView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_painting = false;
    update();
    QWidget::mouseReleaseEvent(event);
}

void RepairView::leaveEvent(QEvent *event)
{
    m_hoverValid = false;
    update();
    QWidget::leaveEvent(event);
}

// ============================ PerspectiveView ============================

PerspectiveView::PerspectiveView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setBackgroundRole(QPalette::NoRole);
    resetQuad();
}

void PerspectiveView::setImage(const QImage &image)
{
    m_preview = makeWorkingImage(image, &m_fullSize);
    resetQuad();
    update();
}

void PerspectiveView::resetQuad()
{
    m_quad[0] = QPointF(0.0, 0.0);
    m_quad[1] = QPointF(1.0, 0.0);
    m_quad[2] = QPointF(1.0, 1.0);
    m_quad[3] = QPointF(0.0, 1.0);
    m_activeCorner = -1;
    if (m_fullSize.isValid())
        emit quadChanged();
    update();
}

void PerspectiveView::setCorner(int index, const QPointF &normalized)
{
    if (index < 0 || index >= 4)
        return;
    m_quad[index] = QPointF(std::clamp(normalized.x(), 0.0, 1.0),
                            std::clamp(normalized.y(), 0.0, 1.0));
    emit quadChanged();
    update();
}

void PerspectiveView::setQuad(const QPolygonF &normalizedQuad)
{
    if (normalizedQuad.size() != 4)
        return;
    for (int i = 0; i < 4; ++i) {
        const QPointF p = normalizedQuad.at(i);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
            return;
    }
    for (int i = 0; i < 4; ++i) {
        const QPointF p = normalizedQuad.at(i);
        m_quad[i] = QPointF(std::clamp(p.x(), 0.0, 1.0), std::clamp(p.y(), 0.0, 1.0));
    }
    m_activeCorner = -1;
    emit quadChanged();
    update();
}

QPolygonF PerspectiveView::quad() const
{
    QPolygonF poly;
    for (int i = 0; i < 4; ++i)
        poly << m_quad[i];
    return poly;
}

QSize PerspectiveView::outputSize() const
{
    return LocalEdit::perspectiveOutputSize(m_fullSize, quad());
}

QRectF PerspectiveView::imageRect() const
{
    return fittedRect(m_preview.size(), size(), 22);
}

QPointF PerspectiveView::toView(const QPointF &normalized) const
{
    const QRectF ir = imageRect();
    return QPointF(ir.left() + normalized.x() * ir.width(),
                   ir.top() + normalized.y() * ir.height());
}

QPointF PerspectiveView::toNormalized(const QPointF &widgetPos) const
{
    const QRectF ir = imageRect();
    if (ir.isEmpty())
        return QPointF();
    return QPointF(std::clamp((widgetPos.x() - ir.left()) / ir.width(), 0.0, 1.0),
                   std::clamp((widgetPos.y() - ir.top()) / ir.height(), 0.0, 1.0));
}

void PerspectiveView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(theme::BgCanvas));
    if (m_preview.isNull()) {
        p.setPen(QColor(theme::Text3));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("请先打开图片"));
        return;
    }
    const QRectF ir = imageRect();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(ir, m_preview);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPolygonF viewQuad;
    for (int i = 0; i < 4; ++i)
        viewQuad << toView(m_quad[i]);

    // 四边形外压暗
    QPainterPath outside;
    outside.setFillRule(Qt::OddEvenFill);
    outside.addRect(ir);
    outside.addPolygon(viewQuad);
    p.setPen(Qt::NoPen);
    p.fillPath(outside, QColor(8, 10, 14, 150));

    // 透视网格（三行三列）
    auto lerp = [](const QPointF &a, const QPointF &b, double t) { return a + (b - a) * t; };
    p.setPen(QPen(QColor(255, 255, 255, 90), 1.0, Qt::DashLine));
    for (int i = 1; i < 3; ++i) {
        const double t = i / 3.0;
        const QPointF top = lerp(viewQuad[0], viewQuad[1], t);
        const QPointF bottom = lerp(viewQuad[3], viewQuad[2], t);
        p.drawLine(top, bottom);
        const QPointF left = lerp(viewQuad[0], viewQuad[3], t);
        const QPointF right = lerp(viewQuad[1], viewQuad[2], t);
        p.drawLine(left, right);
    }

    p.setPen(QPen(QColor(theme::Accent), 2.0));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(viewQuad);

    // 四角手柄
    for (int i = 0; i < 4; ++i) {
        const QPointF v = viewQuad[i];
        const bool active = (i == m_activeCorner);
        p.setPen(QPen(active ? QColor(theme::Accent) : Qt::white, 1.6));
        p.setBrush(active ? QColor(theme::Accent) : QColor(255, 255, 255));
        p.drawRect(QRectF(v.x() - 5.5, v.y() - 5.5, 11, 11));
    }
    drawHintPill(p, this, QStringLiteral("拖动四个角对齐画面边缘，外侧区域会被裁掉"));
}

void PerspectiveView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_preview.isNull())
        return;
    int best = -1;
    double bestDist = 18.0;
    for (int i = 0; i < 4; ++i) {
        const QPointF v = toView(m_quad[i]);
        const double d = std::hypot(v.x() - event->pos().x(), v.y() - event->pos().y());
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    m_activeCorner = best;
    update();
    event->accept();
}

void PerspectiveView::mouseMoveEvent(QMouseEvent *event)
{
    m_hoverValid = true;
    m_hoverWidgetPos = event->pos();
    if (m_activeCorner >= 0) {
        const QPointF n = toNormalized(event->pos());
        m_quad[m_activeCorner] = n;
        emit quadChanged();
    }
    update();
    event->accept();
}

void PerspectiveView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_activeCorner = -1;
        update();
    }
    QWidget::mouseReleaseEvent(event);
}
