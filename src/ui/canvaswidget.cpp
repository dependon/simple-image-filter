/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "canvaswidget.h"
#include "theme.h"

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QMimeData>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {
constexpr qreal kMinZoom = 0.029;
constexpr qreal kMaxZoom = 20.0;
const QColor kCheckerA("#1C1F26");
const QColor kCheckerB("#171A20");
}

CanvasWidget::CanvasWidget(QWidget *parent)
    : QGraphicsView(parent)
{
    setMouseTracking(true);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);
    setRenderHint(QPainter::SmoothPixmapTransform, true);
    setBackgroundRole(QPalette::NoRole);
    setFrameShape(QFrame::NoFrame);
    setAcceptDrops(true);
    viewport()->installEventFilter(this);
    setScene(new QGraphicsScene(this));
}

void CanvasWidget::setImage(const QImage &image)
{
    m_image = image;
    m_pixmap = image.isNull() ? QPixmap() : QPixmap::fromImage(image);
    if (m_original.isNull())
        m_original = image;
    refreshScene();
}

void CanvasWidget::setOriginal(const QImage &image)
{
    m_original = image;
    m_originalPixmap = image.isNull() ? QPixmap() : QPixmap::fromImage(image);
    update();
}

void CanvasWidget::setCheckerboard(bool on)
{
    m_checkerboard = on;
    update();
}

void CanvasWidget::setComparing(bool on)
{
    m_comparing = on;
    update();
}

void CanvasWidget::refreshScene()
{
    scene()->clear();
    m_item = nullptr;
    if (!m_pixmap.isNull()) {
        m_item = scene()->addPixmap(m_pixmap);
        m_item->setTransformationMode(Qt::SmoothTransformation);
        scene()->setSceneRect(QRectF(0, 0, m_pixmap.width(), m_pixmap.height()));
        applyTransform();
        if (m_originalPixmap.isNull())
            m_originalPixmap = m_pixmap;
    } else {
        scene()->setSceneRect(QRectF());
        m_zoom = 1.0;
        emit zoomChanged(100);
    }
    update();
}

void CanvasWidget::applyTransform()
{
    QTransform t;
    t.scale(m_zoom, m_zoom);
    setTransform(t);
    emit zoomChanged(zoomPercent());
}

void CanvasWidget::setZoom(qreal factor)
{
    m_zoom = std::max(kMinZoom, std::min(kMaxZoom, factor));
    applyTransform();
}

void CanvasWidget::zoomBy(qreal factor)
{
    setZoom(m_zoom * factor);
}

void CanvasWidget::zoomIn()  { zoomBy(1.2); }
void CanvasWidget::zoomOut() { zoomBy(1.0 / 1.2); }
int CanvasWidget::zoomPercent() const { return qRound(m_zoom * 100); }

void CanvasWidget::fitWindow()
{
    if (m_pixmap.isNull() || width() <= 0 || height() <= 0)
        return;
    const qreal sx = static_cast<qreal>(width() - 48) / m_pixmap.width();
    const qreal sy = static_cast<qreal>(height() - 48) / m_pixmap.height();
    m_zoom = std::max(kMinZoom, std::min(kMaxZoom, std::min(sx, sy)));
    applyTransform();
    centerOn(scene()->sceneRect().center());
}

void CanvasWidget::actualSize()
{
    setZoom(1.0);
    centerOn(scene()->sceneRect().center());
}

void CanvasWidget::drawBackground(QPainter *painter, const QRectF &rect)
{
    QGraphicsView::drawBackground(painter, rect);
    if (!m_checkerboard)
        return;
    const int tile = 16;
    const int left = static_cast<int>(std::floor(rect.left() / tile)) * tile;
    const int top = static_cast<int>(std::floor(rect.top() / tile)) * tile;
    const int right = static_cast<int>(std::ceil(rect.right() / tile)) * tile;
    const int bottom = static_cast<int>(std::ceil(rect.bottom() / tile)) * tile;
    for (int y = top; y < bottom; y += tile) {
        for (int x = left; x < right; x += tile) {
            painter->fillRect(QRectF(x, y, tile, tile),
                              (((x / tile) + (y / tile)) & 1) ? kCheckerA : kCheckerB);
        }
    }
}

void CanvasWidget::drawForeground(QPainter *painter, const QRectF &rect)
{
    QGraphicsView::drawForeground(painter, rect);
    if (!m_comparing || m_originalPixmap.isNull() || m_pixmap.isNull())
        return;

    const QRectF viewRect = mapToScene(viewport()->rect()).boundingRect();
    const qreal splitX = viewRect.left() + viewRect.width() * m_splitRatio;
    painter->save();
    painter->setClipRect(QRectF(viewRect.left(), viewRect.top(),
                                splitX - viewRect.left(), viewRect.height()));
    painter->drawPixmap(QPointF(0, 0), m_originalPixmap);
    painter->restore();

    // 屏幕空间绘制分割线与拖动圆点
    painter->save();
    painter->setTransform(QTransform());
    const int sx = qRound(viewport()->width() * m_splitRatio);
    painter->setPen(QPen(Qt::white, 1.5));
    painter->drawLine(sx, 0, sx, viewport()->height());
    painter->setBrush(Qt::white);
    painter->setPen(QPen(QColor(theme::Accent), 1.5));
    painter->drawEllipse(QPoint(sx, viewport()->height() / 2), 14, 14);
    painter->setPen(QColor("#181A1F"));
    QFont f = painter->font();
    f.setPointSizeF(7.5);
    f.setBold(true);
    painter->setFont(f);
    painter->drawText(QRect(sx - 14, viewport()->height() / 2 - 14, 28, 28),
                      Qt::AlignCenter, QStringLiteral("◫"));
    painter->restore();
}

void CanvasWidget::wheelEvent(QWheelEvent *event)
{
    if (m_pixmap.isNull()) {
        QGraphicsView::wheelEvent(event);
        return;
    }
    const qreal delta = event->angleDelta().y();
    if (delta == 0)
        return;
    const qreal factor = std::pow(1.2, delta / 120.0);
    setZoom(m_zoom * factor);
    event->accept();
}

void CanvasWidget::resizeEvent(QResizeEvent *event)
{
    QGraphicsView::resizeEvent(event);
    if (hasImage() && m_zoom <= 0) // 首次布局时不做自动缩放，由 MainWindow 调 fitWindow
        fitWindow();
}

bool CanvasWidget::isSupportedFile(const QString &path)
{
    static const QStringList exts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("tif"),
        QStringLiteral("tiff"), QStringLiteral("gif"), QStringLiteral("ico")
    };
    const QString suffix = QFileInfo(path).suffix().toLower();
    return exts.contains(suffix);
}

void CanvasWidget::handleDragEnter(QDragEnterEvent *event)
{
    // 仅在 DragEnter 做校验并接受，绝不在此时加载图片
    const QMimeData *mime = event->mimeData();
    if (!mime || !mime->hasUrls()) {
        event->ignore();
        return;
    }
    const QList<QUrl> urls = mime->urls();
    for (const QUrl &url : urls) {
        if (url.isLocalFile() && isSupportedFile(url.toLocalFile())) {
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void CanvasWidget::dragEnterEvent(QDragEnterEvent *event)
{
    handleDragEnter(event);
}

void CanvasWidget::dropEvent(QDropEvent *event)
{
    handleDrop(event);
}

void CanvasWidget::dragMoveEvent(QDragMoveEvent *event)
{
    event->acceptProposedAction();
}

void CanvasWidget::handleDrop(QDropEvent *event)
{
    const QMimeData *mime = event->mimeData();
    if (mime && mime->hasUrls()) {
        for (const QUrl &url : mime->urls()) {
            if (url.isLocalFile() && isSupportedFile(url.toLocalFile())) {
                emit fileDropped(url.toLocalFile());
                event->acceptProposedAction();
                return;
            }
        }
    }
    event->ignore();
}

void CanvasWidget::mousePressEvent(QMouseEvent *event)
{
    if (m_comparing && !m_originalPixmap.isNull() && event->button() == Qt::LeftButton) {
        const qreal x = static_cast<qreal>(event->pos().x()) / std::max(1, viewport()->width());
        if (std::abs(x - m_splitRatio) < 0.06) {
            m_draggingSplit = true;
            m_splitRatio = std::max(0.02, std::min(0.98, x));
            update();
            return;
        }
    }
    QGraphicsView::mousePressEvent(event);
}

void CanvasWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_draggingSplit) {
        m_splitRatio = std::max(0.02, std::min(0.98,
            static_cast<qreal>(event->pos().x()) / std::max(1, viewport()->width())));
        update();
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_draggingSplit) {
        m_draggingSplit = false;
        return;
    }
    QGraphicsView::mouseReleaseEvent(event);
}

bool CanvasWidget::eventFilter(QObject *obj, QEvent *event)
{
    // QGraphicsView 的 viewport 默认也可能接收拖放，统一转发到视图处理函数
    if (obj == viewport()) {
        switch (event->type()) {
        case QEvent::DragEnter:
            handleDragEnter(static_cast<QDragEnterEvent *>(event));
            return true;
        case QEvent::DragMove:
            dragMoveEvent(static_cast<QDragMoveEvent *>(event));
            return true;
        case QEvent::Drop:
            handleDrop(static_cast<QDropEvent *>(event));
            return true;
        default:
            break;
        }
    }
    return QGraphicsView::eventFilter(obj, event);
}
