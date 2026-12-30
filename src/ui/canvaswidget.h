/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 单一画布：棋盘格背景、锚点缩放、适应窗口、原图分割对比、Drop 阶段安全加载。
 */
#ifndef UI_CANVASWIDGET_H
#define UI_CANVASWIDGET_H

#include <QGraphicsView>
#include <QImage>
#include <QPixmap>

class CanvasWidget : public QGraphicsView
{
    Q_OBJECT
public:
    explicit CanvasWidget(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    QImage image() const { return m_image; }
    void setOriginal(const QImage &image);
    bool hasImage() const { return !m_image.isNull(); }

    void setCheckerboard(bool on);
    bool checkerboard() const { return m_checkerboard; }
    void setComparing(bool on);
    bool comparing() const { return m_comparing; }

    void setZoom(qreal factor);
    void zoomBy(qreal factor);
    void zoomIn();
    void zoomOut();
    void fitWindow();
    void actualSize();
    int zoomPercent() const;

    // 供事件分发与单元测试共用的拖放处理入口
    void handleDragEnter(class QDragEnterEvent *event);
    void handleDrop(class QDropEvent *event);

signals:
    void zoomChanged(int percent);
    void fileDropped(const QString &path);

protected:
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    void drawForeground(QPainter *painter, const QRectF &rect) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void refreshScene();
    void applyTransform();
    static bool isSupportedFile(const QString &path);

    QImage m_image;
    QImage m_original;
    QPixmap m_pixmap;
    QPixmap m_originalPixmap;
    QGraphicsPixmapItem *m_item = nullptr;
    qreal m_zoom = 1.0;
    bool m_checkerboard = true;
    bool m_comparing = false;
    double m_splitRatio = 0.5;
    bool m_draggingSplit = false;
};

#endif // UI_CANVASWIDGET_H
