/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "cropgeometry.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace {

int clampInt(int v, int lo, int hi)
{
    if (hi < lo) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace

double CropGeometry::parseRatio(const QString &text)
{
    const QString s = text.trimmed();
    if (s.isEmpty()) return 0.0;
    const int colon = s.indexOf(QLatin1Char(':'));
    bool ok1 = false, ok2 = false;
    double w = 0.0, h = 0.0;
    if (colon > 0) {
        w = s.left(colon).trimmed().toDouble(&ok1);
        h = s.mid(colon + 1).trimmed().toDouble(&ok2);
    } else {
        w = s.toDouble(&ok1);
        h = 1.0;
        ok2 = true;
    }
    if (!ok1 || !ok2 || w <= 0.0 || h <= 0.0) return 0.0;
    return w / h;
}

QString CropGeometry::formatRatio(double ratio)
{
    if (ratio <= 0.0) return QStringLiteral("自由");
    static const struct { double r; const char *text; } presets[] = {
        {1.0, "1:1"}, {4.0 / 3.0, "4:3"}, {16.0 / 9.0, "16:9"}, {0.75, "3:4"}
    };
    for (const auto &p : presets) {
        if (std::abs(ratio - p.r) < 0.005)
            return QString::fromLatin1(p.text);
    }
    return QString::number(ratio, 'f', 2);
}

CropRect CropGeometry::constrain(const CropRect &rect, const QSize &imageSize,
                                 double aspectRatio, int minSize)
{
    if (imageSize.isEmpty()) return CropRect();
    minSize = std::max(1, minSize);
    CropRect r = rect;
    int maxW = imageSize.width();
    int maxH = imageSize.height();
    if (aspectRatio > 0.0) {
        // 先保证比例，再限制在图像范围内
        const double ar = aspectRatio;
        if (r.width <= 0) r.width = minSize;
        if (r.height <= 0) r.height = minSize;
        if (r.width / static_cast<double>(r.height) > ar)
            r.height = std::max(1, qRound(r.width / ar));
        else
            r.width = std::max(1, qRound(r.height * ar));
        if (r.width > maxW) {
            r.width = maxW;
            r.height = std::max(1, qRound(r.width / ar));
        }
        if (r.height > maxH) {
            r.height = maxH;
            r.width = std::max(1, qRound(r.height * ar));
        }
        if (r.width < minSize) {
            r.width = minSize;
            r.height = std::max(1, qRound(r.width / ar));
        }
        if (r.height < minSize) {
            r.height = minSize;
            r.width = std::max(1, qRound(r.height * ar));
        }
        // 二次边界钳制，保持比例并尽量满足最小尺寸
        if (r.width > maxW || r.height > maxH) {
            const double scale = std::min(maxW / static_cast<double>(r.width),
                                          maxH / static_cast<double>(r.height));
            r.width = std::max(1, static_cast<int>(std::floor(r.width * scale)));
            r.height = std::max(1, qRound(r.width / ar));
        }
    } else {
        r.width = clampInt(r.width, minSize, maxW);
        r.height = clampInt(r.height, minSize, maxH);
    }
    r.width = std::min(r.width, maxW);
    r.height = std::min(r.height, maxH);
    r.x = clampInt(r.x, 0, maxW - r.width);
    r.y = clampInt(r.y, 0, maxH - r.height);
    return r;
}

CropRect CropGeometry::fromPoints(const QPoint &p1, const QPoint &p2, const QSize &imageSize,
                                  double aspectRatio, int minSize)
{
    const int x = std::min(p1.x(), p2.x());
    const int y = std::min(p1.y(), p2.y());
    const int w = std::abs(p2.x() - p1.x()) + 1;
    const int h = std::abs(p2.y() - p1.y()) + 1;
    return constrain(CropRect{x, y, w, h}, imageSize, aspectRatio, minSize);
}

CropRect CropGeometry::withRatio(const CropRect &rect, double aspectRatio,
                                 const QSize &imageSize, int minSize)
{
    if (aspectRatio <= 0.0)
        return constrain(rect, imageSize, 0.0, minSize);
    const double cx = rect.x + rect.width / 2.0;
    const double cy = rect.y + rect.height / 2.0;
    double w = rect.width;
    double h = w / aspectRatio;
    if (h > imageSize.height()) {
        h = imageSize.height();
        w = h * aspectRatio;
    }
    if (w > imageSize.width()) {
        w = imageSize.width();
        h = w / aspectRatio;
    }
    CropRect r;
    r.width = std::max(1, qRound(w));
    r.height = std::max(1, qRound(r.width / aspectRatio));
    r.x = qRound(cx - r.width / 2.0);
    r.y = qRound(cy - r.height / 2.0);
    return constrain(r, imageSize, aspectRatio, minSize);
}

CropRect CropGeometry::resizeHandle(const CropRect &original, Handle handle, const QPoint &delta,
                                    double aspectRatio, const QSize &imageSize, int minSize)
{
    if (handle == NoHandle) return constrain(original, imageSize, aspectRatio, minSize);
    int left = original.x, top = original.y;
    int right = original.x + original.width - 1;
    int bottom = original.y + original.height - 1;
    const bool moveLeft = handle == TopLeft || handle == Left || handle == BottomLeft;
    const bool moveRight = handle == TopRight || handle == Right || handle == BottomRight;
    const bool moveTop = handle == TopLeft || handle == Top || handle == TopRight;
    const bool moveBottom = handle == BottomLeft || handle == Bottom || handle == BottomRight;

    if (moveLeft) left = original.x + delta.x();
    if (moveRight) right = original.x + original.width - 1 + delta.x();
    if (moveTop) top = original.y + delta.y();
    if (moveBottom) bottom = original.y + original.height - 1 + delta.y();
    if (left > right) std::swap(left, right);
    if (top > bottom) std::swap(top, bottom);

    const int w = right - left + 1;
    const int h = bottom - top + 1;
    // 锁定比例时以移动角/边为锚重新计算另一维
    if (aspectRatio > 0.0) {
        const bool horizontal = moveLeft || moveRight;
        const bool vertical = moveTop || moveBottom;
        if (horizontal && !vertical) {
            const int nh = std::max(1, qRound(w / aspectRatio));
            if (moveTop) top = bottom - nh + 1;
            else bottom = top + nh - 1;
        } else if (vertical && !horizontal) {
            const int nw = std::max(1, qRound(h * aspectRatio));
            if (moveLeft) left = right - nw + 1;
            else right = left + nw - 1;
        } else if (horizontal && vertical) {
            if (w / static_cast<double>(h) > aspectRatio) {
                const int nh = std::max(1, qRound(w / aspectRatio));
                if (moveTop) top = bottom - nh + 1;
                else bottom = top + nh - 1;
            } else {
                const int nw = std::max(1, qRound(h * aspectRatio));
                if (moveLeft) left = right - nw + 1;
                else right = left + nw - 1;
            }
        }
    }
    return constrain(CropRect{left, top, right - left + 1, bottom - top + 1},
                     imageSize, aspectRatio, minSize);
}

CropGeometry::Handle CropGeometry::hitTest(const QRectF &selection, const QPoint &pos, int tolerance)
{
    const QPointF pts[8] = {
        selection.topLeft(),
        QPointF(selection.center().x(), selection.top()),
        selection.topRight(),
        QPointF(selection.right(), selection.center().y()),
        selection.bottomRight(),
        QPointF(selection.center().x(), selection.bottom()),
        selection.bottomLeft(),
        QPointF(selection.left(), selection.center().y())
    };
    for (int i = 0; i < 8; ++i) {
        if (std::abs(pos.x() - pts[i].x()) <= tolerance &&
            std::abs(pos.y() - pts[i].y()) <= tolerance)
            return static_cast<Handle>(i);
    }
    return NoHandle;
}

bool CropGeometry::inSelection(const QRectF &selection, const QPoint &pos)
{
    return selection.contains(QPointF(pos));
}

QRectF CropGeometry::toView(const CropRect &rect, const QRectF &imageRect, const QSize &imageSize)
{
    if (imageSize.isEmpty() || imageRect.isEmpty()) return QRectF();
    const double sx = imageRect.width() / imageSize.width();
    const double sy = imageRect.height() / imageSize.height();
    return QRectF(imageRect.left() + rect.x * sx, imageRect.top() + rect.y * sy,
                  rect.width * sx, rect.height * sy);
}

CropRect CropGeometry::fromView(const QRectF &viewRect, const QRectF &imageRect, const QSize &imageSize)
{
    if (imageSize.isEmpty() || imageRect.isEmpty()) return CropRect();
    const double sx = imageSize.width() / imageRect.width();
    const double sy = imageSize.height() / imageRect.height();
    return CropRect{
        qRound((viewRect.left() - imageRect.left()) * sx),
        qRound((viewRect.top() - imageRect.top()) * sy),
        std::max(1, qRound(viewRect.width() * sx)),
        std::max(1, qRound(viewRect.height() * sy))
    };
}

QImage CropGeometry::apply(const QImage &image, const CropRect &rect, CropShape shape)
{
    if (image.isNull()) return QImage();
    const QRect clipped = rect.toQRect().intersected(image.rect());
    if (clipped.isEmpty()) return QImage();
    QImage out = image.copy(clipped).convertToFormat(QImage::Format_ARGB32);
    if (shape == CropShape::Ellipse) {
        QImage mask(out.size(), QImage::Format_ARGB32);
        mask.fill(Qt::transparent);
        QPainter p(&mask);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QRectF(0.5, 0.5, out.width() - 1.0, out.height() - 1.0));
        p.end();
        QPainter p2(&out);
        p2.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p2.drawImage(0, 0, mask);
        p2.end();
    }
    return out;
}

QRectF CropGeometry::fittedImageRect(const QSize &imageSize, const QSize &widgetSize, int margin)
{
    if (imageSize.isEmpty() || widgetSize.isEmpty()) return QRectF();
    const double availW = std::max(1.0, widgetSize.width() - 2.0 * margin);
    const double availH = std::max(1.0, widgetSize.height() - 2.0 * margin);
    const double scale = std::min(availW / imageSize.width(), availH / imageSize.height());
    const double w = imageSize.width() * scale;
    const double h = imageSize.height() * scale;
    return QRectF((widgetSize.width() - w) / 2.0, (widgetSize.height() - h) / 2.0, w, h);
}
