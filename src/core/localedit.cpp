/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "localedit.h"
#include "filterpipeline.h"

#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

inline int clamp255(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

inline double clamp01(double v)
{
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

inline int round255(double v)
{
    return clamp255(static_cast<int>(std::lround(v)));
}

inline double smoothstep(double e0, double e1, double x)
{
    if (e1 <= e0)
        return x < e0 ? 0.0 : 1.0;
    const double t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0 - 2.0 * t);
}

QImage ensureArgb(const QImage &src)
{
    return src.convertToFormat(QImage::Format_ARGB32);
}

QImage boxBlurRgb(const QImage &src, int radius, int passes = 2)
{
    QImage img = ensureArgb(src);
    if (radius < 1 || img.isNull())
        return img;
    const int w = img.width();
    const int h = img.height();
    const int win = 2 * radius + 1;
    const int bufLen = std::max(w, h) + win + 1;
    std::vector<int> pr(bufLen), pg(bufLen), pb(bufLen);
    std::vector<QRgb> buf(static_cast<size_t>(std::max(w, h)));
    const int half = win / 2;

    for (int pass = 0; pass < passes; ++pass) {
        for (int y = 0; y < h; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < w; ++x)
                buf[static_cast<size_t>(x)] = line[x];
            pr[0] = pg[0] = pb[0] = 0;
            for (int k = 0; k < w + win; ++k) {
                const int xi = std::max(0, std::min(w - 1, k - radius));
                const QRgb p = buf[static_cast<size_t>(xi)];
                pr[k + 1] = pr[k] + qRed(p);
                pg[k + 1] = pg[k] + qGreen(p);
                pb[k + 1] = pb[k] + qBlue(p);
            }
            for (int x = 0; x < w; ++x) {
                const int r = (pr[x + win] - pr[x] + half) / win;
                const int g = (pg[x + win] - pg[x] + half) / win;
                const int b = (pb[x + win] - pb[x] + half) / win;
                line[x] = qRgba(r, g, b, qAlpha(buf[static_cast<size_t>(x)]));
            }
        }
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y)
                buf[static_cast<size_t>(y)] = reinterpret_cast<QRgb *>(img.scanLine(y))[x];
            pr[0] = pg[0] = pb[0] = 0;
            for (int k = 0; k < h + win; ++k) {
                const int yi = std::max(0, std::min(h - 1, k - radius));
                const QRgb p = buf[static_cast<size_t>(yi)];
                pr[k + 1] = pr[k] + qRed(p);
                pg[k + 1] = pg[k] + qGreen(p);
                pb[k + 1] = pb[k] + qBlue(p);
            }
            for (int y = 0; y < h; ++y) {
                const int r = (pr[y + win] - pr[y] + half) / win;
                const int g = (pg[y + win] - pg[y] + half) / win;
                const int b = (pb[y + win] - pb[y] + half) / win;
                reinterpret_cast<QRgb *>(img.scanLine(y))[x]
                    = qRgba(r, g, b, qAlpha(buf[static_cast<size_t>(y)]));
            }
        }
    }
    return img;
}

QImage mosaicLayer(const QImage &src, int block)
{
    QImage img = ensureArgb(src);
    if (block < 2 || img.isNull())
        return img;
    const int w = img.width();
    const int h = img.height();
    for (int by = 0; by < h; by += block) {
        for (int bx = 0; bx < w; bx += block) {
            const int x1 = std::min(w, bx + block);
            const int y1 = std::min(h, by + block);
            long long sr = 0, sg = 0, sb = 0, sa = 0;
            int n = 0;
            for (int y = by; y < y1; ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = bx; x < x1; ++x) {
                    sr += qRed(line[x]);
                    sg += qGreen(line[x]);
                    sb += qBlue(line[x]);
                    sa += qAlpha(line[x]);
                    ++n;
                }
            }
            if (n <= 0)
                continue;
            const QRgb avg = qRgba(static_cast<int>(sr / n), static_cast<int>(sg / n),
                                   static_cast<int>(sb / n), static_cast<int>(sa / n));
            for (int y = by; y < y1; ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = bx; x < x1; ++x)
                    line[x] = avg;
            }
        }
    }
    return img;
}

QImage unsharpLayer(const QImage &src, int radius, double amount)
{
    QImage img = ensureArgb(src);
    if (radius < 1 || amount <= 0.0)
        return img;
    const QImage blurred = boxBlurRgb(img, radius, 2);
    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = round255(qRed(line[x]) + amount * (qRed(line[x]) - qRed(bl[x])));
            const int g = round255(qGreen(line[x]) + amount * (qGreen(line[x]) - qGreen(bl[x])));
            const int b = round255(qBlue(line[x]) + amount * (qBlue(line[x]) - qBlue(bl[x])));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage healInpaint(const QImage &src, const QImage &maskGray)
{
    QImage img = ensureArgb(src);
    const int w = img.width();
    const int h = img.height();
    QImage m = maskGray.size() == img.size()
        ? maskGray.convertToFormat(QImage::Format_Grayscale8)
        : LocalEdit::scaleMask(maskGray, img.size());
    if (img.isNull() || m.isNull())
        return img;

    std::vector<QRgb> px(static_cast<size_t>(w) * h);
    std::vector<unsigned char> hole(static_cast<size_t>(w) * h, 0);
    int remaining = 0;
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        const uchar *ml = m.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            px[idx] = line[x];
            if (ml[x] > 96) {
                hole[idx] = 1;
                ++remaining;
            }
        }
    }
    if (remaining == 0 || remaining == w * h)
        return img;

    std::vector<int> queue;
    queue.reserve(static_cast<size_t>(remaining));
    // 从洞边缘向内做 BFS 扩散填充
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            if (!hole[idx])
                continue;
            const bool edge = (x > 0 && !hole[idx - 1]) || (x + 1 < w && !hole[idx + 1])
                || (y > 0 && !hole[idx - w]) || (y + 1 < h && !hole[idx + w]);
            if (edge)
                queue.push_back(static_cast<int>(idx));
        }
    }
    size_t head = 0;
    while (head < queue.size() && remaining > 0) {
        const size_t idx = static_cast<size_t>(queue[head++]);
        if (!hole[idx])
            continue;
        const int x = static_cast<int>(idx % w);
        const int y = static_cast<int>(idx / w);
        double sr = 0, sg = 0, sb = 0, sa = 0;
        int n = 0;
        const int dx[4] = {-1, 1, 0, 0};
        const int dy[4] = {0, 0, -1, 1};
        for (int k = 0; k < 4; ++k) {
            const int nx = x + dx[k];
            const int ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h)
                continue;
            const size_t nidx = static_cast<size_t>(ny) * w + nx;
            if (hole[nidx])
                continue;
            const QRgb p = px[nidx];
            sr += qRed(p);
            sg += qGreen(p);
            sb += qBlue(p);
            sa += qAlpha(p);
            ++n;
        }
        if (n == 0) {
            // 重新入队等待相邻像素被填充
            queue.push_back(static_cast<int>(idx));
            continue;
        }
        px[idx] = qRgba(round255(sr / n), round255(sg / n), round255(sb / n),
                        round255(sa / n));
        hole[idx] = 0;
        --remaining;
        for (int k = 0; k < 4; ++k) {
            const int nx = x + dx[k];
            const int ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h)
                continue;
            const size_t nidx = static_cast<size_t>(ny) * w + nx;
            if (hole[nidx])
                queue.push_back(static_cast<int>(nidx));
        }
    }

    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x)
            line[x] = px[static_cast<size_t>(y) * w + x];
    }
    return img;
}

QImage contentAwareInpaint(const QImage &src, const QImage &maskGray)
{
    QImage img = ensureArgb(src);
    const int w = img.width();
    const int h = img.height();
    QImage m = maskGray.size() == img.size()
        ? maskGray.convertToFormat(QImage::Format_Grayscale8)
        : LocalEdit::scaleMask(maskGray, img.size());
    if (img.isNull() || m.isNull())
        return img;

    std::vector<QRgb> px(static_cast<size_t>(w) * h);
    std::vector<unsigned char> hole(static_cast<size_t>(w) * h, 0);
    int remaining = 0;
    int minX = w, maxX = -1, minY = h, maxY = -1;
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        const uchar *ml = m.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            px[idx] = line[x];
            if (ml[x] > 96) {
                hole[idx] = 1;
                ++remaining;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (remaining == 0 || remaining == w * h)
        return img;

    const int P = 4; // 9x9 patch
    const int searchR = std::max(36, std::min(std::max(w, h) / 5, 96));

    auto holeInRect = [&](int x0, int y0, int x1, int y1) -> bool {
        for (int y = y0; y <= y1; ++y) {
            const unsigned char *row = hole.data() + static_cast<size_t>(y) * w;
            for (int x = x0; x <= x1; ++x)
                if (row[x])
                    return true;
        }
        return false;
    };

    while (remaining > 0) {
        // 1) 选一个上下文最完整的边界 patch 作为填充目标
        int bestX = -1, bestY = -1, bestKnown = -1;
        const int scanX0 = minX, scanX1 = maxX, scanY0 = minY, scanY1 = maxY;
        for (int y = scanY0; y <= scanY1; ++y) {
            for (int x = scanX0; x <= scanX1; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (!hole[idx])
                    continue;
                const bool boundary = (x > 0 && !hole[idx - 1]) || (x + 1 < w && !hole[idx + 1])
                    || (y > 0 && !hole[idx - w]) || (y + 1 < h && !hole[idx + w]);
                if (!boundary)
                    continue;
                const int px0 = std::max(0, x - P), px1 = std::min(w - 1, x + P);
                const int py0 = std::max(0, y - P), py1 = std::min(h - 1, y + P);
                int known = 0;
                for (int yy = py0; yy <= py1; ++yy) {
                    const unsigned char *row = hole.data() + static_cast<size_t>(yy) * w;
                    for (int xx = px0; xx <= px1; ++xx)
                        if (!row[xx])
                            ++known;
                }
                if (known > bestKnown) {
                    bestKnown = known;
                    bestX = x;
                    bestY = y;
                }
            }
        }
        if (bestX < 0)
            break;

        const int tx0 = std::max(0, bestX - P), tx1 = std::min(w - 1, bestX + P);
        const int ty0 = std::max(0, bestY - P), ty1 = std::min(h - 1, bestY + P);

        // 2) 在局部窗口内搜索最相似的“完全已知”源 patch
        double bestErr = 1e18;
        int srcX = -1, srcY = -1;
        auto evalCandidate = [&](int cx, int cy) {
            const int sx0 = cx - (bestX - tx0), sx1 = cx + (tx1 - bestX);
            const int sy0 = cy - (bestY - ty0), sy1 = cy + (ty1 - bestY);
            if (sx0 < 0 || sy0 < 0 || sx1 >= w || sy1 >= h)
                return;
            if (holeInRect(sx0, sy0, sx1, sy1))
                return;
            double err = 0.0;
            for (int y = ty0; y <= ty1; ++y) {
                const QRgb *trow = px.data() + static_cast<size_t>(y) * w;
                const unsigned char *hrow = hole.data() + static_cast<size_t>(y) * w;
                const QRgb *srow = px.data() + static_cast<size_t>(sy0 + (y - ty0)) * w;
                for (int x = tx0; x <= tx1; ++x) {
                    if (hrow[x])
                        continue;
                    const QRgb a = trow[x];
                    const QRgb b = srow[cx + (x - bestX)];
                    const double dr = qRed(a) - qRed(b);
                    const double dg = qGreen(a) - qGreen(b);
                    const double db = qBlue(a) - qBlue(b);
                    err += dr * dr + dg * dg + db * db;
                }
            }
            // 稍微偏好近处的纹理，避免无意义的远距离跳变
            const double dist = std::hypot(double(cx - bestX), double(cy - bestY));
            err += dist * 2.0;
            if (err < bestErr) {
                bestErr = err;
                srcX = cx;
                srcY = cy;
            }
        };

        const int x0 = std::max(0, bestX - searchR);
        const int x1 = std::min(w - 1, bestX + searchR);
        const int y0 = std::max(0, bestY - searchR);
        const int y1 = std::min(h - 1, bestY + searchR);
        for (int cy = y0; cy <= y1; cy += 2)
            for (int cx = x0; cx <= x1; cx += 2)
                evalCandidate(cx, cy);
        if (srcX >= 0) {
            const int rx = srcX, ry = srcY;
            for (int cy = std::max(y0, ry - 2); cy <= std::min(y1, ry + 2); ++cy)
                for (int cx = std::max(x0, rx - 2); cx <= std::min(x1, rx + 2); ++cx)
                    evalCandidate(cx, cy);
        }
        if (srcX < 0) {
            // 局部窗口找不到干净 patch 时，扩大为全图稀疏搜索
            const int step = std::max(2, std::min(w, h) / 60);
            for (int cy = P; cy < h - P; cy += step)
                for (int cx = P; cx < w - P; cx += step)
                    evalCandidate(cx, cy);
        }
        if (srcX < 0)
            break;

        // 3) 用源 patch 填充目标 patch 中的未知像素
        bool filledAny = false;
        for (int y = ty0; y <= ty1; ++y) {
            for (int x = tx0; x <= tx1; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (!hole[idx])
                    continue;
                const int sx = srcX + (x - bestX);
                const int sy = srcY + (y - bestY);
                px[idx] = px[static_cast<size_t>(sy) * w + sx];
                hole[idx] = 0;
                --remaining;
                filledAny = true;
            }
        }
        if (!filledAny)
            break;
        // 缩小包围盒（可选：只要边界还在范围内）
        while (minY <= maxY && !holeInRect(minX, minY, maxX, minY))
            ++minY;
        while (minY <= maxY && !holeInRect(minX, maxY, maxX, maxY))
            --maxY;
        while (minX <= maxX && !holeInRect(minX, minY, minX, maxY))
            ++minX;
        while (minX <= maxX && !holeInRect(maxX, minY, maxX, maxY))
            --maxX;
    }

    // 若仍有少量未填上的像素（极端情况），用扩散方式兜底
    if (remaining > 0) {
        for (int y = 0; y < h; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < w; ++x)
                line[x] = px[static_cast<size_t>(y) * w + x];
        }
        QImage mask(static_cast<int>(w), static_cast<int>(h), QImage::Format_Grayscale8);
        for (int y = 0; y < h; ++y) {
            uchar *ml = mask.scanLine(y);
            for (int x = 0; x < w; ++x)
                ml[x] = hole[static_cast<size_t>(y) * w + x] ? 255 : 0;
        }
        return healInpaint(img, mask);
    }

    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x)
            line[x] = px[static_cast<size_t>(y) * w + x];
    }
    return img;
}

} // namespace

namespace LocalEdit {

QList<LocalEffect> effects()
{
    return {LocalEffect::Blur, LocalEffect::Mosaic, LocalEffect::ExposureUp,
            LocalEffect::ExposureDown, LocalEffect::Saturate, LocalEffect::Desaturate,
            LocalEffect::Warm, LocalEffect::Cool, LocalEffect::Sharpen,
            LocalEffect::BlackWhite};
}

QString effectName(LocalEffect effect)
{
    switch (effect) {
    case LocalEffect::Blur:        return QStringLiteral("模糊");
    case LocalEffect::Mosaic:      return QStringLiteral("马赛克");
    case LocalEffect::ExposureUp:  return QStringLiteral("提亮");
    case LocalEffect::ExposureDown:return QStringLiteral("压暗");
    case LocalEffect::Saturate:    return QStringLiteral("增饱和");
    case LocalEffect::Desaturate:  return QStringLiteral("降饱和");
    case LocalEffect::Warm:        return QStringLiteral("暖色");
    case LocalEffect::Cool:        return QStringLiteral("冷色");
    case LocalEffect::Sharpen:     return QStringLiteral("锐化");
    case LocalEffect::BlackWhite:   return QStringLiteral("局部黑白");
    }
    return QString();
}

QString repairName(RepairMode mode)
{
    switch (mode) {
    case RepairMode::Heal: return QStringLiteral("污点修复");
    case RepairMode::ContentAware: return QStringLiteral("内容识别消除");
    case RepairMode::AiInpaint: return QStringLiteral("AI 智能消除");
    }
    return QStringLiteral("内容识别消除");
}

QImage linearMask(const QSize &size, const QPointF &startN, const QPointF &endN, bool invert)
{
    if (size.isEmpty())
        return QImage();
    QImage mask(size, QImage::Format_Grayscale8);
    if (mask.isNull())
        return mask;
    const double w = size.width();
    const double h = size.height();
    const double sx = startN.x() * w;
    const double sy = startN.y() * h;
    double dx = (endN.x() - startN.x()) * w;
    double dy = (endN.y() - startN.y()) * h;
    double len2 = dx * dx + dy * dy;
    if (len2 < 1e-6) {
        dx = 1.0;
        dy = 0.0;
        len2 = 1.0;
    }
    for (int y = 0; y < h; ++y) {
        uchar *line = mask.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const double t = clamp01(((x + 0.5 - sx) * dx + (y + 0.5 - sy) * dy) / len2);
            double v = t * t * (3.0 - 2.0 * t);
            if (invert)
                v = 1.0 - v;
            line[x] = static_cast<uchar>(round255(v * 255.0));
        }
    }
    return mask;
}

QImage radialMask(const QSize &size, const QRectF &rectN, double feather, bool invert)
{
    if (size.isEmpty())
        return QImage();
    QImage mask(size, QImage::Format_Grayscale8);
    if (mask.isNull())
        return mask;
    const double w = size.width();
    const double h = size.height();
    const double cx = (rectN.x() + rectN.width() * 0.5) * w;
    const double cy = (rectN.y() + rectN.height() * 0.5) * h;
    const double rx = std::max(1.0, rectN.width() * w * 0.5);
    const double ry = std::max(1.0, rectN.height() * h * 0.5);
    const double f = clamp01(feather / 100.0);
    const double inner = std::min(0.995, 1.0 - 0.96 * f);
    for (int y = 0; y < h; ++y) {
        uchar *line = mask.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const double nx = (x + 0.5 - cx) / rx;
            const double ny = (y + 0.5 - cy) / ry;
            const double d = std::sqrt(nx * nx + ny * ny);
            double v = 1.0 - smoothstep(inner, 1.0, d);
            if (invert)
                v = 1.0 - v;
            line[x] = static_cast<uchar>(round255(v * 255.0));
        }
    }
    return mask;
}

QImage invertMask(const QImage &gray)
{
    if (gray.isNull())
        return gray;
    QImage out = gray.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < out.height(); ++y) {
        uchar *line = out.scanLine(y);
        for (int x = 0; x < out.width(); ++x)
            line[x] = static_cast<uchar>(255 - line[x]);
    }
    return out;
}

QImage alphaToMask(const QImage &argb)
{
    if (argb.isNull())
        return QImage();
    const int w = argb.width();
    const int h = argb.height();
    QImage mask(w, h, QImage::Format_Grayscale8);
    const QImage src = argb.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        uchar *ml = mask.scanLine(y);
        for (int x = 0; x < w; ++x)
            ml[x] = static_cast<uchar>(qAlpha(line[x]));
    }
    return mask;
}

QImage scaleMask(const QImage &gray, const QSize &size)
{
    if (gray.isNull() || size.isEmpty())
        return QImage();
    if (gray.size() == size)
        return gray.convertToFormat(QImage::Format_Grayscale8);
    // 先转 RGB 再缩放，避免部分 Qt 版本对灰度图平滑缩放支持不完整
    QImage rgb = gray.convertToFormat(QImage::Format_Grayscale8)
                     .convertToFormat(QImage::Format_RGB32)
                     .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return rgb.convertToFormat(QImage::Format_Grayscale8);
}

QImage effectLayer(const QImage &base, LocalEffect effect, int strength)
{
    if (base.isNull())
        return base;
    const int s = std::max(0, std::min(100, strength));
    if (s == 0)
        return ensureArgb(base);
    const int w = base.width();
    const int h = base.height();
    const int shortSide = std::min(w, h);

    switch (effect) {
    case LocalEffect::Blur: {
        const int radius = std::max(1, static_cast<int>(std::lround(shortSide * 0.012 * s / 100.0)));
        return boxBlurRgb(base, radius, 2);
    }
    case LocalEffect::Mosaic: {
        const int block = std::max(3, static_cast<int>(std::lround(shortSide * 0.020 * s / 100.0)));
        return mosaicLayer(base, block);
    }
    case LocalEffect::Sharpen: {
        const int radius = std::max(1, shortSide / 700);
        return unsharpLayer(base, radius, 0.4 + 1.2 * s / 100.0);
    }
    case LocalEffect::ExposureUp: {
        FilterSpec spec;
        spec.brightness = s;
        return FilterPipeline::applySync(base, spec);
    }
    case LocalEffect::ExposureDown: {
        FilterSpec spec;
        spec.brightness = -s;
        return FilterPipeline::applySync(base, spec);
    }
    case LocalEffect::Saturate: {
        FilterSpec spec;
        spec.saturation = s;
        return FilterPipeline::applySync(base, spec);
    }
    case LocalEffect::Desaturate: {
        FilterSpec spec;
        spec.saturation = -s;
        return FilterPipeline::applySync(base, spec);
    }
    case LocalEffect::Warm: {
        FilterSpec spec;
        spec.temperature = s;
        return FilterPipeline::applySync(base, spec);
    }
    case LocalEffect::Cool: {
        FilterSpec spec;
        spec.temperature = -s;
        return FilterPipeline::applySync(base, spec);
    }
    case LocalEffect::BlackWhite: {
        FilterSpec spec;
        spec.saturation = -100;
        return FilterPipeline::applySync(base, spec);
    }
    }
    return ensureArgb(base);
}

QImage blendMasked(const QImage &base, const QImage &effect, const QImage &mask, int strength)
{
    if (base.isNull())
        return base;
    QImage out = ensureArgb(base);
    const int w = out.width();
    const int h = out.height();
    const int s = std::max(0, std::min(100, strength));
    if (s == 0 || mask.isNull())
        return out;

    QImage fx = effect.size() == out.size()
        ? ensureArgb(effect)
        : ensureArgb(effect).scaled(out.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage m = mask.size() == out.size() ? mask.convertToFormat(QImage::Format_Grayscale8)
                                         : scaleMask(mask, out.size());
    if (fx.isNull() || m.isNull())
        return out;
    const double strengthK = s / 100.0;

    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        const QRgb *fxLine = reinterpret_cast<const QRgb *>(fx.constScanLine(y));
        const uchar *mLine = m.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (mLine[x] == 0)
                continue;
            const double k = mLine[x] / 255.0 * strengthK;
            if (k <= 0.0)
                continue;
            const QRgb b = line[x];
            const QRgb f = fxLine[x];
            line[x] = qRgba(round255(qRed(b) * (1.0 - k) + qRed(f) * k),
                            round255(qGreen(b) * (1.0 - k) + qGreen(f) * k),
                            round255(qBlue(b) * (1.0 - k) + qBlue(f) * k),
                            qAlpha(b));
        }
    }
    return out;
}

QImage applyLocal(const QImage &base, const QImage &mask, LocalEffect effect, int strength)
{
    if (base.isNull() || mask.isNull())
        return base;
    const int s = std::max(0, std::min(100, strength));
    if (s == 0)
        return ensureArgb(base);
    const QImage fx = effectLayer(base, effect, s);
    return blendMasked(base, fx, mask, s);
}

QImage repair(const QImage &base, const QImage &maskGray, RepairMode mode)
{
    if (base.isNull() || maskGray.isNull())
        return base;
    if (mode == RepairMode::Heal)
        return healInpaint(base, maskGray);
    return contentAwareInpaint(base, maskGray);
}

QSize perspectiveOutputSize(const QSize &sourceSize, const QPolygonF &quadN)
{
    if (sourceSize.isEmpty() || quadN.size() < 4)
        return sourceSize;
    auto pt = [&](int i) {
        return QPointF(quadN[i].x() * sourceSize.width(), quadN[i].y() * sourceSize.height());
    };
    auto dist = [](const QPointF &a, const QPointF &b) {
        return std::hypot(a.x() - b.x(), a.y() - b.y());
    };
    const double w = (dist(pt(0), pt(1)) + dist(pt(3), pt(2))) * 0.5;
    const double h = (dist(pt(0), pt(3)) + dist(pt(1), pt(2))) * 0.5;
    const int ow = std::max(1, std::min(16000, static_cast<int>(std::lround(w))));
    const int oh = std::max(1, std::min(16000, static_cast<int>(std::lround(h))));
    return QSize(ow, oh);
}

QImage perspectiveWarp(const QImage &base, const QPolygonF &quadN, const QSize &outputSize)
{
    if (base.isNull() || outputSize.isEmpty() || quadN.size() < 4)
        return base;
    const QImage src = ensureArgb(base);
    QPolygonF srcQuad;
    for (int i = 0; i < 4; ++i)
        srcQuad << QPointF(quadN[i].x() * src.width(), quadN[i].y() * src.height());
    QPolygonF dstQuad;
    dstQuad << QPointF(0, 0) << QPointF(outputSize.width(), 0)
            << QPointF(outputSize.width(), outputSize.height())
            << QPointF(0, outputSize.height());
    QTransform t;
    if (!QTransform::quadToQuad(srcQuad, dstQuad, t))
        return src;

    bool opaque = true;
    for (int y = 0; y < src.height() && opaque; y += std::max(1, src.height() / 64)) {
        const QRgb *line = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        for (int x = 0; x < src.width(); x += std::max(1, src.width() / 64)) {
            if (qAlpha(line[x]) != 255) {
                opaque = false;
                break;
            }
        }
    }

    QImage out(outputSize, QImage::Format_ARGB32);
    out.fill(opaque ? QColor(255, 255, 255) : Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setTransform(t);
    p.drawImage(0, 0, src);
    p.end();
    return out;
}

} // namespace LocalEdit
