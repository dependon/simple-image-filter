/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TESTHELPERS_H
#define TESTHELPERS_H

#include <QImage>
#include <QString>

#include <algorithm>

namespace TestHelpers {

// 确定性渐变 + 半透明角落，用于像素级断言
inline QImage makeImage(int w = 64, int h = 48)
{
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int r = (x * 255) / std::max(1, w - 1);
            const int g = (y * 255) / std::max(1, h - 1);
            const int b = (r + g) / 2;
            const int a = (x < 4 && y < 4) ? 128 : 255;
            img.setPixelColor(x, y, QColor(r, g, b, a));
        }
    }
    return img;
}

inline QString writePng(const QString &path, const QImage &img = makeImage())
{
    if (img.save(path, "PNG")) return path;
    return QString();
}

inline double averageLuma(const QImage &img)
{
    if (img.isNull()) return 0.0;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    double sum = 0.0;
    int count = 0;
    for (int y = 0; y < rgb.height(); y += 2) {
        for (int x = 0; x < rgb.width(); x += 2) {
            sum += qGray(rgb.pixel(x, y));
            ++count;
        }
    }
    return count ? sum / count : 0.0;
}

inline double averageAlpha(const QImage &img)
{
    if (img.isNull()) return 0.0;
    const QImage argb = img.convertToFormat(QImage::Format_ARGB32);
    double sum = 0.0;
    int count = 0;
    for (int y = 0; y < argb.height(); y += 2) {
        for (int x = 0; x < argb.width(); x += 2) {
            sum += qAlpha(argb.pixel(x, y));
            ++count;
        }
    }
    return count ? sum / count : 0.0;
}

} // namespace TestHelpers

#endif // TESTHELPERS_H
