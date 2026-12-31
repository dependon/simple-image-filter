/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 局部编辑相关的交互画布：局部调整（画笔 / 线性渐变 / 径向渐变）、消除修复涂抹、文档透视四角。
 */
#ifndef UI_LOCALVIEWS_H
#define UI_LOCALVIEWS_H

#include "core/localedit.h"

#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QWidget>

enum class LocalMaskTool { Brush = 0, Linear = 1, Radial = 2 };

class LocalAdjustView : public QWidget
{
    Q_OBJECT
public:
    explicit LocalAdjustView(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    QSize workingSize() const { return m_base.size(); }
    QImage workingImage() const { return m_base; }
    QImage compositePreview() const;
    QImage maskForSize(const QSize &size) const;
    bool hasMaskContent() const;

    void setTool(LocalMaskTool tool);
    LocalMaskTool tool() const { return m_tool; }
    void setEffect(LocalEdit::LocalEffect effect);
    void setStrength(int strength);
    void setBrushSize(int px);
    int brushSize() const { return m_brushSize; }
    void setBrushFeather(int percent);
    void setBrushErase(bool erase);
    void setInvert(bool invert);
    void clearMask();

    // 供测试与自动化调用：在归一化坐标处点一下画笔
    void paintBrushAt(const QPointF &normalized);
    // 供测试使用：直接设置渐变 / 径向参数
    void setLinearGradient(const QPointF &startN, const QPointF &endN);
    void setRadialArea(const QRectF &rectN);

    QRectF imageRect() const;

signals:
    void maskChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void ensureMaskCache() const;
    void ensureCaches() const;
    void markMaskDirty();
    void paintDab(const QPointF &workingPx, bool erase);
    void drawBrushCursor(QPainter &p) const;
    QPointF toNormalized(const QPointF &widgetPos) const;

    QImage m_base;
    QImage m_brushMask;
    LocalMaskTool m_tool = LocalMaskTool::Brush;
    LocalEdit::LocalEffect m_effect = LocalEdit::LocalEffect::Blur;
    int m_strength = 60;
    int m_brushSize = 56;
    int m_brushFeather = 50;
    bool m_brushErase = false;
    bool m_invert = false;

    bool m_hasLinear = false;
    QPointF m_linearStart{0.5, 0.3};
    QPointF m_linearEnd{0.5, 0.7};
    bool m_draggingLinear = false;

    bool m_hasRadial = false;
    QRectF m_radialRect{0.3, 0.25, 0.4, 0.5};
    QPointF m_radialAnchor;
    bool m_draggingRadial = false;

    bool m_painting = false;
    QPointF m_lastPaintN;
    bool m_hoverValid = false;
    QPointF m_hoverWidgetPos;

    mutable QImage m_maskCache;
    mutable QImage m_overlayCache;
    mutable QImage m_compositeCache;
    mutable bool m_maskDirty = true;
    mutable bool m_overlayDirty = true;
    mutable bool m_compositeDirty = true;
    mutable bool m_maskHasContent = false;
};

class RepairView : public QWidget
{
    Q_OBJECT
public:
    explicit RepairView(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    QSize workingSize() const { return m_base.size(); }
    QImage maskForSize(const QSize &size) const;
    bool hasMaskContent() const;
    void setBrushSize(int px);
    int brushSize() const { return m_brushSize; }
    void clearMask();
    void paintBrushAt(const QPointF &normalized);

signals:
    void maskChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void paintDab(const QPointF &workingPx);
    QPointF toNormalized(const QPointF &widgetPos) const;
    QRectF imageRect() const;

    QImage m_base;
    QImage m_mask;
    int m_brushSize = 48;
    bool m_painting = false;
    QPointF m_lastPaintN;
    bool m_hoverValid = false;
    QPointF m_hoverWidgetPos;
    mutable QImage m_overlayCache;
    mutable bool m_overlayDirty = true;
};

class PerspectiveView : public QWidget
{
    Q_OBJECT
public:
    explicit PerspectiveView(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    QPolygonF quad() const;
    QSize fullSize() const { return m_fullSize; }
    QSize outputSize() const;
    void resetQuad();
    void setCorner(int index, const QPointF &normalized);
    // 预填四角（归一化坐标，顺序：左上、右上、右下、左下）；非法四边形直接忽略
    void setQuad(const QPolygonF &normalizedQuad);
    QRectF imageRect() const;

signals:
    void quadChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QPointF toView(const QPointF &normalized) const;
    QPointF toNormalized(const QPointF &widgetPos) const;

    QImage m_preview;
    QSize m_fullSize;
    QPointF m_quad[4];
    int m_activeCorner = -1;
    bool m_hoverValid = false;
    QPointF m_hoverWidgetPos;
};

#endif // UI_LOCALVIEWS_H
