/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "cropview.h"
#include "theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>

#include <algorithm>

CropView::CropView(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(480, 400);
    setMouseTracking(true);
    setBackgroundRole(QPalette::NoRole);
}

void CropView::setImage(const QImage &image)
{
    m_image = image;
    resetSelection();
    update();
}

void CropView::resetSelection()
{
    if (m_image.isNull()) {
        m_selection = CropRect();
    } else {
        const int w = m_image.width(), h = m_image.height();
        m_selection = CropGeometry::constrain(CropRect{qRound(w * 0.1), qRound(h * 0.1),
                                                       qRound(w * 0.8), qRound(h * 0.8)},
                                              m_image.size(), m_aspectRatio);
    }
    emit selectionChanged(m_selection);
    update();
}

void CropView::setSelection(const CropRect &rect)
{
    const CropRect next = CropGeometry::constrain(rect, m_image.size(), m_aspectRatio);
    if (next != m_selection) {
        m_selection = next;
        emit selectionChanged(m_selection);
        update();
    }
}

CropRect CropView::normalizedSelection() const
{
    return CropGeometry::constrain(m_selection, m_image.size(), m_aspectRatio);
}

void CropView::setAspectRatio(double ratio)
{
    m_aspectRatio = ratio;
    if (!m_image.isNull())
        setSelection(CropGeometry::withRatio(m_selection, ratio, m_image.size()));
    update();
}

void CropView::setShape(CropShape shape)
{
    m_shape = shape;
    update();
}

void CropView::setMaskOpacity(double opacity)
{
    m_maskOpacity = std::max(0.0, std::min(1.0, opacity));
    update();
}

QImage CropView::croppedImage() const
{
    return CropGeometry::apply(m_image, normalizedSelection(), m_shape);
}

QRectF CropView::imageRect() const
{
    return CropGeometry::fittedImageRect(m_image.size(), size(), 16);
}

QRectF CropView::selectionViewRect() const
{
    return CropGeometry::toView(m_selection, imageRect(), m_image.size());
}

QPoint CropView::toImagePos(const QPoint &widgetPos) const
{
    const QRectF ir = imageRect();
    if (ir.isEmpty()) return QPoint();
    const double sx = m_image.width() / ir.width();
    const double sy = m_image.height() / ir.height();
    return QPoint(qRound((widgetPos.x() - ir.left()) * sx),
                  qRound((widgetPos.y() - ir.top()) * sy));
}

void CropView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(theme::BgCanvas));
    if (m_image.isNull()) return;

    const QRectF ir = imageRect();
    p.drawImage(ir, m_image);
    p.setPen(QPen(QColor(theme::Border), 1));
    p.drawRect(ir.adjusted(-0.5, -0.5, 0.5, 0.5));

    const QRectF sel = selectionViewRect();
    // 遮罩：用 even-odd 路径一次性绘制选区外暗化层
    QPainterPath mask;
    mask.setFillRule(Qt::OddEvenFill);
    mask.addRect(ir);
    mask.addRect(sel);
    p.setPen(Qt::NoPen);
    p.fillPath(mask, QColor(8, 10, 14, qRound(255 * m_maskOpacity)));

    // 三分线
    p.setPen(QPen(QColor(255, 255, 255, 110), 1));
    for (int i = 1; i < 3; ++i) {
        const double x = sel.left() + sel.width() * i / 3.0;
        const double y = sel.top() + sel.height() * i / 3.0;
        p.drawLine(QPointF(x, sel.top()), QPointF(x, sel.bottom()));
        p.drawLine(QPointF(sel.left(), y), QPointF(sel.right(), y));
    }
    // 选区边框（椭圆模式额外显示轮廓提示）
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRect(sel);
    if (m_shape == CropShape::Ellipse) {
        p.setPen(QPen(QColor(theme::Accent), 1.5, Qt::DashLine));
        p.drawEllipse(sel.adjusted(1, 1, -1, -1));
    }
    // 8 个白色手柄
    const QPointF pts[8] = {
        sel.topLeft(), QPointF(sel.center().x(), sel.top()), sel.topRight(),
        QPointF(sel.right(), sel.center().y()), sel.bottomRight(),
        QPointF(sel.center().x(), sel.bottom()), sel.bottomLeft(),
        QPointF(sel.left(), sel.center().y())
    };
    p.setPen(QPen(QColor(theme::Accent), 1));
    p.setBrush(Qt::white);
    for (const auto &pt : pts)
        p.drawRect(QRectF(pt.x() - 4, pt.y() - 4, 8, 8));
}

void CropView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    update();
}

void CropView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_image.isNull()) return;
    const QRectF sel = selectionViewRect();
    m_activeHandle = CropGeometry::hitTest(sel, event->pos(), 10);
    m_movingSelection = (m_activeHandle == CropGeometry::NoHandle &&
                         CropGeometry::inSelection(sel, event->pos()));
    if (m_activeHandle != CropGeometry::NoHandle || m_movingSelection) {
        m_dragStartSelection = m_selection;
        m_dragStartImagePos = toImagePos(event->pos());
        event->accept();
    }
}

void CropView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_image.isNull()) return;
    if (m_activeHandle != CropGeometry::NoHandle || m_movingSelection) {
        const QPoint cur = toImagePos(event->pos());
        const QPoint delta = cur - m_dragStartImagePos;
        if (m_activeHandle != CropGeometry::NoHandle) {
            setSelection(CropGeometry::resizeHandle(m_dragStartSelection, m_activeHandle,
                                                    delta, m_aspectRatio, m_image.size()));
        } else {
            CropRect moved = m_dragStartSelection;
            moved.x += delta.x();
            moved.y += delta.y();
            setSelection(CropGeometry::constrain(moved, m_image.size(), m_aspectRatio));
        }
        event->accept();
        return;
    }
    updateCursor(event->pos());
}

void CropView::mouseReleaseEvent(QMouseEvent *event)
{
    m_activeHandle = CropGeometry::NoHandle;
    m_movingSelection = false;
    updateCursor(event->pos());
    QWidget::mouseReleaseEvent(event);
}

void CropView::updateCursor(const QPoint &pos)
{
    const QRectF sel = selectionViewRect();
    const CropGeometry::Handle h = CropGeometry::hitTest(sel, pos, 10);
    switch (h) {
    case CropGeometry::TopLeft:
    case CropGeometry::BottomRight: setCursor(Qt::SizeFDiagCursor); break;
    case CropGeometry::TopRight:
    case CropGeometry::BottomLeft: setCursor(Qt::SizeBDiagCursor); break;
    case CropGeometry::Top:
    case CropGeometry::Bottom: setCursor(Qt::SizeVerCursor); break;
    case CropGeometry::Left:
    case CropGeometry::Right: setCursor(Qt::SizeHorCursor); break;
    default:
        setCursor(CropGeometry::inSelection(sel, pos) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        break;
    }
}
