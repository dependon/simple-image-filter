/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 裁剪几何纯逻辑（无界面依赖，便于全功能单元测试）：
 * 选区约束、比例锁定、手柄缩放、坐标映射、矩形/椭圆蒙版输出。
 */
#ifndef CROPGEOMETRY_H
#define CROPGEOMETRY_H

#include <QImage>
#include <QMetaType>
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>

enum class CropShape {
    Rect = 0,
    Ellipse = 1
};

struct CropRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    CropRect() = default;
    CropRect(int x_, int y_, int w_, int h_) : x(x_), y(y_), width(w_), height(h_) {}

    QRect toQRect() const { return QRect(x, y, width, height); }
    bool operator==(const CropRect &o) const {
        return x == o.x && y == o.y && width == o.width && height == o.height;
    }
    bool operator!=(const CropRect &o) const { return !(*this == o); }
};

Q_DECLARE_METATYPE(CropRect)
Q_DECLARE_METATYPE(CropShape)

class CropGeometry
{
public:
    enum Handle {
        NoHandle = -1,
        TopLeft = 0, Top, TopRight, Right,
        BottomRight, Bottom, BottomLeft, Left
    };

    // 解析 "4:3" / "1:1" / "1.5" 等比例文本，失败返回 <=0
    static double parseRatio(const QString &text);
    static QString formatRatio(double ratio);

    // 把任意选区约束到图像范围内；aspectRatio>0 时保持宽高比
    static CropRect constrain(const CropRect &rect, const QSize &imageSize,
                              double aspectRatio = 0.0, int minSize = 8);
    // 由两个对角点生成选区
    static CropRect fromPoints(const QPoint &p1, const QPoint &p2, const QSize &imageSize,
                               double aspectRatio = 0.0, int minSize = 8);
    // 改变宽高比时以选区中心为锚点重建选区
    static CropRect withRatio(const CropRect &rect, double aspectRatio,
                              const QSize &imageSize, int minSize = 8);
    // 按手柄拖动增量更新选区（对边保持不动）
    static CropRect resizeHandle(const CropRect &original, Handle handle, const QPoint &delta,
                                 double aspectRatio, const QSize &imageSize, int minSize = 8);

    // 命中测试：返回鼠标位置对应的手柄，或 NoHandle
    static Handle hitTest(const QRectF &selection, const QPoint &pos, int tolerance = 10);
    static bool inSelection(const QRectF &selection, const QPoint &pos);

    // 像素坐标 <-> 视图坐标
    static QRectF toView(const CropRect &rect, const QRectF &imageRect, const QSize &imageSize);
    static CropRect fromView(const QRectF &viewRect, const QRectF &imageRect, const QSize &imageSize);

    // 按选区与形状裁剪，输出 ARGB32 图像（椭圆带平滑透明蒙版）
    static QImage apply(const QImage &image, const CropRect &rect = CropRect(),
                        CropShape shape = CropShape::Rect);
    // 计算整体显示区域（保持原图比例，居中）
    static QRectF fittedImageRect(const QSize &imageSize, const QSize &widgetSize, int margin = 16);
};

#endif // CROPGEOMETRY_H
