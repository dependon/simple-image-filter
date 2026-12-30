/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 交互式裁剪画布：拖拽选区、8 手柄缩放、比例锁定、三分线、矩形/椭圆蒙版。
 */
#ifndef UI_CROPVIEW_H
#define UI_CROPVIEW_H

#include "core/cropgeometry.h"

#include <QImage>
#include <QPoint>
#include <QWidget>

class CropView : public QWidget
{
    Q_OBJECT
public:
    explicit CropView(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    QImage image() const { return m_image; }
    void setSelection(const CropRect &rect);
    CropRect selection() const { return m_selection; }
    CropRect normalizedSelection() const;
    void setAspectRatio(double ratio);
    double aspectRatio() const { return m_aspectRatio; }
    void setShape(CropShape shape);
    CropShape shape() const { return m_shape; }
    void setMaskOpacity(double opacity); // 0.0 ~ 1.0
    double maskOpacity() const { return m_maskOpacity; }

    QImage croppedImage() const;
    QRectF imageRect() const;
    QRectF selectionViewRect() const;
    void resetSelection();

signals:
    void selectionChanged(const CropRect &rect);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QPoint toImagePos(const QPoint &widgetPos) const;
    void updateCursor(const QPoint &pos);

    QImage m_image;
    CropRect m_selection;
    CropRect m_dragStartSelection;
    QPoint m_dragStartImagePos;
    double m_aspectRatio = 0.0;
    CropShape m_shape = CropShape::Rect;
    double m_maskOpacity = 0.6;
    CropGeometry::Handle m_activeHandle = CropGeometry::NoHandle;
    bool m_movingSelection = false;
};

#endif // UI_CROPVIEW_H
