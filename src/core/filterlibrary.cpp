/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 滤镜实现。所有预设统一接收 ARGB32 图像并返回同尺寸图像，不改变 alpha 通道；
 * 像素循环基于 scanLine 指针与预计算 LUT，模糊/光晕使用可分离盒式模糊（O(N)），
 * 保证 4K 图片与缩略图生成都能在可接受的时间内完成。
 */
#include "filterlibrary.h"
#include "api/imageapi.h"

#include <QPainter>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <vector>

namespace {

using LutArray = std::array<std::array<unsigned char, 256>, 3>;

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

inline double luma709(double r, double g, double b)
{
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

inline double srgbToLinear(double c)
{
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

inline double linearToSrgb(double c)
{
    c = clamp01(c);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

inline double smoothstep(double e0, double e1, double x)
{
    if (e1 <= e0)
        return x < e0 ? 0.0 : 1.0;
    const double t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0 - 2.0 * t);
}

inline double hash01(int x, int y, int seed)
{
    quint32 h = static_cast<quint32>(x) * 374761393u
              + static_cast<quint32>(y) * 668265263u
              + static_cast<quint32>(seed) * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFFu) / static_cast<double>(0xFFFFFFu);
}

QImage toArgb(const QImage &src)
{
    return src.convertToFormat(QImage::Format_ARGB32);
}

template <typename F>
QImage mapPixels(const QImage &src, F &&fn)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int r = qRed(line[x]);
            int g = qGreen(line[x]);
            int b = qBlue(line[x]);
            const int a = qAlpha(line[x]);
            fn(x, y, r, g, b);
            line[x] = qRgba(clamp255(r), clamp255(g), clamp255(b), a);
        }
    }
    return img;
}

// maker(t, r, g, b)：输入归一化后的通道值 0..1，输出 0..255 的新通道值
template <typename F>
QImage withLut(const QImage &src, F &&maker)
{
    LutArray lut{};
    for (int v = 0; v < 256; ++v) {
        double r = v, g = v, b = v;
        maker(v / 255.0, r, g, b);
        lut[0][v] = static_cast<unsigned char>(round255(r));
        lut[1][v] = static_cast<unsigned char>(round255(g));
        lut[2][v] = static_cast<unsigned char>(round255(b));
    }
    return mapPixels(src, [&](int, int, int &r, int &g, int &b) {
        r = lut[0][clamp255(r)];
        g = lut[1][clamp255(g)];
        b = lut[2][clamp255(b)];
    });
}

void applySatContrast(QImage &img, double sat, double contrast, double pivot = 127.5)
{
    if (std::abs(sat - 1.0) < 1e-6 && std::abs(contrast - 1.0) < 1e-6)
        return;
    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            double r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            if (std::abs(contrast - 1.0) > 1e-6) {
                r = std::clamp(pivot + (r - pivot) * contrast, 0.0, 255.0);
                g = std::clamp(pivot + (g - pivot) * contrast, 0.0, 255.0);
                b = std::clamp(pivot + (b - pivot) * contrast, 0.0, 255.0);
            }
            if (std::abs(sat - 1.0) > 1e-6) {
                const double l = luma709(r, g, b);
                r = l + (r - l) * sat;
                g = l + (g - l) * sat;
                b = l + (b - l) * sat;
            }
            line[x] = qRgba(round255(r), round255(g), round255(b), qAlpha(line[x]));
        }
    }
}

void applyVignette(QImage &img, double strength)
{
    if (img.isNull() || strength <= 0.0)
        return;
    const int w = img.width();
    const int h = img.height();
    const double cx = (w - 1) * 0.5;
    const double cy = (h - 1) * 0.5;
    const double maxD = std::sqrt(cx * cx + cy * cy);
    if (maxD < 1e-6)
        return;
    for (int y = 0; y < h; ++y) {
        const double dy = y - cy;
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const double dx = x - cx;
            const double d = std::sqrt(dx * dx + dy * dy) / maxD;
            const double k = 1.0 - strength * smoothstep(0.35, 1.0, d);
            line[x] = qRgba(round255(qRed(line[x]) * k),
                            round255(qGreen(line[x]) * k),
                            round255(qBlue(line[x]) * k),
                            qAlpha(line[x]));
        }
    }
}

void applyGrain(QImage &img, double amount, int seed)
{
    if (img.isNull() || amount <= 0.0)
        return;
    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const double n = (hash01(x, y, seed) - 0.5) * 2.0 * amount;
            line[x] = qRgba(round255(qRed(line[x]) + n),
                            round255(qGreen(line[x]) + n),
                            round255(qBlue(line[x]) + n),
                            qAlpha(line[x]));
        }
    }
}

// 可分离盒式模糊（边缘钳制），重复 2 次近似高斯
QImage boxBlurRgb(const QImage &src, int radius, int passes = 2)
{
    QImage img = toArgb(src);
    if (radius < 1 || img.isNull())
        return img;
    const int w = img.width();
    const int h = img.height();
    const int win = 2 * radius + 1;
    const int bufLen = std::max(w, h) + win + 1;
    std::vector<int> pr(bufLen), pg(bufLen), pb(bufLen);
    std::vector<QRgb> buf(std::max(w, h));
    const int half = win / 2;

    for (int pass = 0; pass < passes; ++pass) {
        // 水平
        for (int y = 0; y < h; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < w; ++x)
                buf[x] = line[x];
            pr[0] = pg[0] = pb[0] = 0;
            for (int k = 0; k < w + win; ++k) {
                const int xi = std::max(0, std::min(w - 1, k - radius));
                const QRgb p = buf[xi];
                pr[k + 1] = pr[k] + qRed(p);
                pg[k + 1] = pg[k] + qGreen(p);
                pb[k + 1] = pb[k] + qBlue(p);
            }
            for (int x = 0; x < w; ++x) {
                const int r = (pr[x + win] - pr[x] + half) / win;
                const int g = (pg[x + win] - pg[x] + half) / win;
                const int b = (pb[x + win] - pb[x] + half) / win;
                line[x] = qRgba(r, g, b, qAlpha(buf[x]));
            }
        }
        // 垂直
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y)
                buf[y] = reinterpret_cast<QRgb *>(img.scanLine(y))[x];
            pr[0] = pg[0] = pb[0] = 0;
            for (int k = 0; k < h + win; ++k) {
                const int yi = std::max(0, std::min(h - 1, k - radius));
                const QRgb p = buf[yi];
                pr[k + 1] = pr[k] + qRed(p);
                pg[k + 1] = pg[k] + qGreen(p);
                pb[k + 1] = pb[k] + qBlue(p);
            }
            for (int y = 0; y < h; ++y) {
                const int r = (pr[y + win] - pr[y] + half) / win;
                const int g = (pg[y + win] - pg[y] + half) / win;
                const int b = (pb[y + win] - pb[y] + half) / win;
                reinterpret_cast<QRgb *>(img.scanLine(y))[x]
                    = qRgba(r, g, b, qAlpha(buf[y]));
            }
        }
    }
    return img;
}

std::vector<float> lumaVector(const QImage &img)
{
    const int w = img.width();
    const int h = img.height();
    std::vector<float> out(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            out[static_cast<size_t>(y) * w + x]
                = static_cast<float>(luma709(qRed(line[x]), qGreen(line[x]), qBlue(line[x])));
    }
    return out;
}

QImage unsharp(const QImage &src, int radius, double amount)
{
    if (radius < 1 || amount <= 0.0)
        return toArgb(src);
    QImage img = toArgb(src);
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

// 提取高光并做屏幕叠加，模拟高光晕开 / 柔光
void addBloom(QImage &img, double threshold, int radius, double strength,
              double tr = 1.0, double tg = 1.0, double tb = 1.0)
{
    if (img.isNull() || strength <= 0.0)
        return;
    const int w = img.width();
    const int h = img.height();
    QImage mask(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        QRgb *m = reinterpret_cast<QRgb *>(mask.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const double l = luma709(qRed(line[x]), qGreen(line[x]), qBlue(line[x]));
            const double wgt = clamp01((l - threshold) / std::max(1.0, 255.0 - threshold));
            const int v = round255(255.0 * wgt);
            m[x] = qRgba(v, v, v, 255);
        }
    }
    mask = boxBlurRgb(mask, std::max(1, radius), 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *m = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const double g = qRed(m[x]) / 255.0 * strength;
            const double lr = clamp255(255.0 * g * tr);
            const double lg = clamp255(255.0 * g * tg);
            const double lb = clamp255(255.0 * g * tb);
            const double r = 255.0 - (255.0 - qRed(line[x])) * (255.0 - lr) / 255.0;
            const double gg = 255.0 - (255.0 - qGreen(line[x])) * (255.0 - lg) / 255.0;
            const double b = 255.0 - (255.0 - qBlue(line[x])) * (255.0 - lb) / 255.0;
            line[x] = qRgba(round255(r), round255(gg), round255(b), qAlpha(line[x]));
        }
    }
}

void rgbToHsv(double r, double g, double b, double &h, double &s, double &v)
{
    r /= 255.0; g /= 255.0; b /= 255.0;
    const double mx = std::max({r, g, b});
    const double mn = std::min({r, g, b});
    const double d = mx - mn;
    v = mx;
    s = mx <= 1e-9 ? 0.0 : d / mx;
    if (d <= 1e-9) {
        h = 0.0;
        return;
    }
    if (mx == r)
        h = 60.0 * std::fmod((g - b) / d, 6.0);
    else if (mx == g)
        h = 60.0 * ((b - r) / d + 2.0);
    else
        h = 60.0 * ((r - g) / d + 4.0);
    if (h < 0.0)
        h += 360.0;
}

void hsvToRgb(double h, double s, double v, double &r, double &g, double &b)
{
    h = std::fmod(h, 360.0);
    if (h < 0.0)
        h += 360.0;
    const double c = v * s;
    const double x = c * (1.0 - std::fabs(std::fmod(h / 60.0, 2.0) - 1.0));
    const double m = v - c;
    double rr = 0.0, gg = 0.0, bb = 0.0;
    if (h < 60.0) { rr = c; gg = x; }
    else if (h < 120.0) { rr = x; gg = c; }
    else if (h < 180.0) { gg = c; bb = x; }
    else if (h < 240.0) { gg = x; bb = c; }
    else if (h < 300.0) { rr = x; bb = c; }
    else { rr = c; bb = x; }
    r = (rr + m) * 255.0;
    g = (gg + m) * 255.0;
    b = (bb + m) * 255.0;
}

// 一维滑动最小值滤波（分别沿水平和垂直方向），用于去雾的暗通道
std::vector<unsigned char> minFilter(const std::vector<unsigned char> &src, int w, int h, int radius)
{
    if (radius < 1)
        return src;
    std::vector<unsigned char> tmp(static_cast<size_t>(w) * h);
    std::vector<unsigned char> out(static_cast<size_t>(w) * h);
    const int win = 2 * radius + 1;
    std::deque<int> dq;

    std::vector<unsigned char> ext(static_cast<size_t>(w) + 2 * radius);
    for (int y = 0; y < h; ++y) {
        for (int k = 0; k < w + 2 * radius; ++k) {
            const int xi = std::max(0, std::min(w - 1, k - radius));
            ext[static_cast<size_t>(k)] = src[static_cast<size_t>(y) * w + xi];
        }
        dq.clear();
        for (int k = 0; k < w + 2 * radius; ++k) {
            while (!dq.empty() && dq.front() <= k - win)
                dq.pop_front();
            while (!dq.empty() && ext[static_cast<size_t>(dq.back())] >= ext[static_cast<size_t>(k)])
                dq.pop_back();
            dq.push_back(k);
            if (k >= 2 * radius)
                tmp[static_cast<size_t>(y) * w + (k - 2 * radius)] = ext[static_cast<size_t>(dq.front())];
        }
    }

    ext.resize(static_cast<size_t>(h) + 2 * radius);
    for (int x = 0; x < w; ++x) {
        for (int k = 0; k < h + 2 * radius; ++k) {
            const int yi = std::max(0, std::min(h - 1, k - radius));
            ext[static_cast<size_t>(k)] = tmp[static_cast<size_t>(yi) * w + x];
        }
        dq.clear();
        for (int k = 0; k < h + 2 * radius; ++k) {
            while (!dq.empty() && dq.front() <= k - win)
                dq.pop_front();
            while (!dq.empty() && ext[static_cast<size_t>(dq.back())] >= ext[static_cast<size_t>(k)])
                dq.pop_back();
            dq.push_back(k);
            if (k >= 2 * radius)
                out[static_cast<size_t>(k - 2 * radius) * w + x] = ext[static_cast<size_t>(dq.front())];
        }
    }
    return out;
}

// ============================ 扫描件 ============================

// 先按大尺度背景模糊做逐通道光照/偏色校正，再针对文档做后续处理
QImage flattenIllumination(QImage img)
{
    const int w = img.width();
    const int h = img.height();
    int radius = std::max(6, std::min(w, h) / 20);
    radius = std::min(radius, 96);
    const QImage bg = boxBlurRgb(img, radius, 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(bg.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const double br = std::max(30, qRed(bl[x]));
            const double bgc = std::max(30, qGreen(bl[x]));
            const double bb = std::max(30, qBlue(bl[x]));
            // 把纸面归一化到 238 左右，阴影/偏色一并拉平
            const double r = qRed(line[x]) * 238.0 / br;
            const double g = qGreen(line[x]) * 238.0 / bgc;
            const double b = qBlue(line[x]) * 238.0 / bb;
            line[x] = qRgba(round255(r), round255(g), round255(b), qAlpha(line[x]));
        }
    }
    return img;
}

QImage filterDocScan(const QImage &src)
{
    QImage img = flattenIllumination(toArgb(src));

    // 色阶拉伸：纸面 → 纯白，墨迹 → 深黑；中间保留少量层次避免边缘断裂
    LutArray lut{};
    for (int v = 0; v < 256; ++v) {
        const double t = clamp01((v / 255.0 - 0.13) / (0.84 - 0.13));
        const double o = 255.0 * std::pow(t, 0.92);
        const int ov = round255(o);
        lut[0][v] = lut[1][v] = lut[2][v] = static_cast<unsigned char>(ov);
    }
    img = mapPixels(img, [&](int, int, int &r, int &g, int &b) {
        r = lut[0][clamp255(r)];
        g = lut[1][clamp255(g)];
        b = lut[2][clamp255(b)];
    });
    applySatContrast(img, 0.80, 1.0);
    // 锐化文字边缘
    img = unsharp(img, 2, 0.65);
    return img;
}

QImage filterDocScanBW(const QImage &src)
{
    QImage img = flattenIllumination(toArgb(src));
    const int w = img.width();
    const int h = img.height();

    // 积分图 + 局部均值自适应阈值（Bradley），抗阴影与渐变
    std::vector<long long> integ(static_cast<size_t>(w + 1) * (h + 1), 0);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        long long rowSum = 0;
        for (int x = 0; x < w; ++x) {
            rowSum += qGray(line[x]);
            integ[static_cast<size_t>(y + 1) * (w + 1) + x + 1]
                = integ[static_cast<size_t>(y) * (w + 1) + x + 1] + rowSum;
        }
    }
    const int r = std::max(4, std::min(w, h) / 10);
    const int rClamped = std::min(r, 160);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const int y0 = std::max(0, y - rClamped);
        const int y1 = std::min(h - 1, y + rClamped);
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - rClamped);
            const int x1 = std::min(w - 1, x + rClamped);
            const long long sum =
                integ[static_cast<size_t>(y1 + 1) * (w + 1) + x1 + 1]
                - integ[static_cast<size_t>(y0) * (w + 1) + x1 + 1]
                - integ[static_cast<size_t>(y1 + 1) * (w + 1) + x0]
                + integ[static_cast<size_t>(y0) * (w + 1) + x0];
            const int count = (x1 - x0 + 1) * (y1 - y0 + 1);
            const double mean = static_cast<double>(sum) / count;
            const double gray = qGray(line[x]);
            const double threshold = mean * 0.90;
            // 软边过渡，避免文字边缘出现明显锯齿
            const double ink = clamp01((threshold - gray) / 18.0 + 0.5);
            const int v = round255(255.0 * (1.0 - ink));
            line[x] = qRgba(v, v, v, qAlpha(line[x]));
        }
    }
    return img;
}

// ============================ 人像 ============================

QImage filterJapaneseFresh(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        // 低对比、抬阴影；阴影偏青蓝，高光微粉
        r = 255.0 * (0.07 + 0.84 * t) + 8.0 * t * t - 5.0 * s * s;
        g = 255.0 * (0.09 + 0.86 * t) + 2.0 * t * t + 4.0 * s * s;
        b = 255.0 * (0.11 + 0.87 * t) + 2.0 * t * t + 14.0 * s * s;
    });
    applySatContrast(img, 0.80, 0.92);
    return img;
}

QImage filterCreamSkin(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int radius = std::max(2, std::min(w, h) / 40);
    const QImage blurred = boxBlurRgb(img, radius, 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = round255(qRed(line[x]) * 0.6 + qRed(bl[x]) * 0.4);
            const int g = round255(qGreen(line[x]) * 0.6 + qGreen(bl[x]) * 0.4);
            const int b = round255(qBlue(line[x]) * 0.6 + qBlue(bl[x]) * 0.4);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    img = withLut(img, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        r = 255.0 * (0.07 + 0.87 * t) + 6.0 * t * t + 4.0 * s * s;
        g = 255.0 * (0.065 + 0.85 * t) + 2.0 * t * t + 4.0 * s * s;
        b = 255.0 * (0.06 + 0.82 * t) - 1.0 * t * t + 4.0 * s * s;
    });
    applySatContrast(img, 1.02, 0.95);
    addBloom(img, 185, std::max(2, std::min(w, h) / 60), 0.22, 1.0, 0.95, 0.88);
    return img;
}

QImage filterCoolFair(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int radius = std::max(2, std::min(w, h) / 60);
    const QImage blurred = boxBlurRgb(img, radius, 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = round255(qRed(line[x]) * 0.72 + qRed(bl[x]) * 0.28);
            const int g = round255(qGreen(line[x]) * 0.72 + qGreen(bl[x]) * 0.28);
            const int b = round255(qBlue(line[x]) * 0.72 + qBlue(bl[x]) * 0.28);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    img = withLut(img, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        r = 255.0 * (0.07 + 0.90 * t) + 4.0 * t * t;
        g = 255.0 * (0.075 + 0.90 * t) + 1.0 * t * t;
        b = 255.0 * (0.085 + 0.91 * t) + 4.0 * t * t + 3.0 * s * s;
    });
    applySatContrast(img, 0.86, 0.94);
    return img;
}

// ============================ 风光 ============================

QImage filterTealOrange(const QImage &src)
{
    QImage img = toArgb(src);
    applySatContrast(img, 1.18, 1.12);
    img = mapPixels(img, [](int, int, int &r, int &g, int &b) {
        const double l = luma709(r, g, b) / 255.0;
        const double ws = (1.0 - l) * (1.0 - l);
        const double wh = l * l;
        // 暗部压向青蓝，亮部推向橙黄
        r = round255(r - 16.0 * ws + 18.0 * wh);
        g = round255(g + 6.0 * ws + 7.0 * wh);
        b = round255(b + 18.0 * ws - 14.0 * wh);
    });
    return img;
}

QImage filterHdrClear(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int radius = std::max(3, std::min(w, h) / 32);
    const QImage blurred = boxBlurRgb(img, radius, 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = round255(qRed(line[x]) + 0.5 * (qRed(line[x]) - qRed(bl[x])));
            const int g = round255(qGreen(line[x]) + 0.5 * (qGreen(line[x]) - qGreen(bl[x])));
            const int b = round255(qBlue(line[x]) + 0.5 * (qBlue(line[x]) - qBlue(bl[x])));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    img = withLut(img, [](double t, double &r, double &g, double &b) {
        const double k = clamp01((t * 255.0 - 8.0) / (247.0 - 8.0));
        const double s = k * k * (3.0 - 2.0 * k);
        const double o = 255.0 * (0.75 * k + 0.25 * s);
        r = g = b = o;
    });
    applySatContrast(img, 1.14, 1.04);
    img = unsharp(img, 2, 0.25);
    return img;
}

QImage filterDehaze(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int N = w * h;

    // 暗通道 = min(R,G,B) 的最小值滤波
    std::vector<unsigned char> dark(static_cast<size_t>(N));
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            dark[static_cast<size_t>(y) * w + x] = static_cast<unsigned char>(std::min({r, g, b}));
        }
    }
    const int radius = std::max(3, std::min(w, h) / 40);
    dark = minFilter(dark, w, h, radius);

    // 大气光 A：取暗通道最亮 0.1% 像素的平均颜色
    int hist[256] = {0};
    for (int i = 0; i < N; ++i)
        ++hist[dark[static_cast<size_t>(i)]];
    const int need = std::max(1, N / 1000);
    int threshold = 255;
    int acc = 0;
    for (int v = 255; v >= 0; --v) {
        acc += hist[v];
        if (acc >= need) {
            threshold = v;
            break;
        }
    }
    double ar = 0.0, ag = 0.0, ab = 0.0;
    int cnt = 0;
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            if (dark[static_cast<size_t>(y) * w + x] >= threshold) {
                ar += qRed(line[x]);
                ag += qGreen(line[x]);
                ab += qBlue(line[x]);
                ++cnt;
            }
        }
    }
    if (cnt > 0) {
        ar /= cnt;
        ag /= cnt;
        ab /= cnt;
    } else {
        ar = ag = ab = 240.0;
    }
    const double aLuma = std::max(1.0, luma709(ar, ag, ab));

    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const double t = std::max(0.30, 1.0 - 0.6 * dark[static_cast<size_t>(y) * w + x] / aLuma);
            const double r = (qRed(line[x]) - ar) / t + ar;
            const double g = (qGreen(line[x]) - ag) / t + ag;
            const double b = (qBlue(line[x]) - ab) / t + ab;
            line[x] = qRgba(round255(r), round255(g), round255(b), qAlpha(line[x]));
        }
    }
    applySatContrast(img, 1.02, 1.03);
    img = unsharp(img, 2, 0.15);
    return img;
}

QImage filterMoody(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        // 压暗整体、抬一点暗部并偏青蓝
        r = 255.0 * (0.02 + 0.72 * t) + 4.0 * s * s;
        g = 255.0 * (0.035 + 0.76 * t) + 4.0 * s * s;
        b = 255.0 * (0.05 + 0.80 * t) + 6.0 * s * s;
    });
    applySatContrast(img, 0.72, 1.05);
    addBloom(img, 205, std::max(2, std::min(img.width(), img.height()) / 55), 0.18, 0.90, 0.95, 1.0);
    applyVignette(img, 0.38);
    return img;
}

QImage filterGoldenHour(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        r = 255.0 * (0.05 + 0.88 * t) + 6.0 * t * t + 2.0 * s * s;
        g = 255.0 * (0.04 + 0.83 * t) + 2.0 * t * t + 2.0 * s * s;
        b = 255.0 * (0.04 + 0.72 * t) + 4.0 * s * s;
    });
    applySatContrast(img, 1.10, 1.05);
    addBloom(img, 180, std::max(3, std::min(img.width(), img.height()) / 50), 0.30, 1.0, 0.86, 0.62);
    return img;
}

// ============================ 风格 / 胶片 ============================

QImage filterHongKongRetro(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        const double c = t * t * (3.0 - 2.0 * t);
        const double k = 0.35 * t + 0.65 * c;
        r = 255.0 * (0.05 + 0.85 * k) + 8.0 * k * k + 4.0 * s * s;
        g = 255.0 * (0.07 + 0.84 * k) + 6.0 * k * k + 8.0 * s * s;
        b = 255.0 * (0.04 + 0.70 * k) + 2.0 * s * s;
    });
    applySatContrast(img, 0.92, 1.08);
    addBloom(img, 190, std::max(2, std::min(img.width(), img.height()) / 50), 0.18, 1.0, 0.92, 0.78);
    applyGrain(img, 7.0, 1997);
    applyVignette(img, 0.34);
    return img;
}

QImage filterPortraFilm(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        r = 255.0 * (0.055 + 0.88 * t) + 6.0 * t * t + 4.0 * s * s;
        g = 255.0 * (0.06 + 0.85 * t) + 3.0 * t * t + 3.0 * s * s;
        b = 255.0 * (0.065 + 0.80 * t) + 3.0 * s * s;
    });
    applySatContrast(img, 0.90, 0.94);
    addBloom(img, 195, std::max(2, std::min(img.width(), img.height()) / 55), 0.16, 1.0, 0.94, 0.86);
    applyGrain(img, 3.0, 400);
    return img;
}

QImage filterClassicChrome(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        const double c = t * t * (3.0 - 2.0 * t);
        const double k = 0.3 * t + 0.7 * c;
        r = 255.0 * (0.05 + 0.85 * k) + 4.0 * k * k;
        g = 255.0 * (0.055 + 0.84 * k) + 2.0 * k * k + 2.0 * s * s;
        b = 255.0 * (0.06 + 0.80 * k) + 6.0 * s * s;
    });
    applySatContrast(img, 0.72, 1.06);
    applyGrain(img, 2.0, 707);
    return img;
}

QImage filterLightLeak(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        r = 255.0 * (0.10 + 0.80 * t) + 4.0 * t * t + 3.0 * s * s;
        g = 255.0 * (0.09 + 0.78 * t) + 2.0 * t * t + 2.0 * s * s;
        b = 255.0 * (0.08 + 0.68 * t);
    });
    applySatContrast(img, 0.82, 0.94);

    const int w = img.width();
    const int h = img.height();
    const double cx = w * 0.92;
    const double cy = h * 0.08;
    const double radius = std::max(1.0, std::max(w, h) * 0.85);
    // 暖色漏光从右上角向左下角衰减
    img = mapPixels(img, [&](int x, int y, int &r, int &g, int &b) {
        const double d = std::hypot(x - cx, y - cy) / radius;
        const double leak = std::pow(clamp01(1.0 - d), 2.4) * 0.9;
        const double lr = 255.0 * leak;
        const double lg = 255.0 * leak * 0.62;
        const double lb = 255.0 * leak * 0.32;
        r = round255(255.0 - (255.0 - r) * (255.0 - lr) / 255.0);
        g = round255(255.0 - (255.0 - g) * (255.0 - lg) / 255.0);
        b = round255(255.0 - (255.0 - b) * (255.0 - lb) / 255.0);
    });
    applyGrain(img, 5.0, 1985);
    applyVignette(img, 0.25);
    return img;
}

QImage filterNeonCyber(const QImage &src)
{
    QImage img = toArgb(src);
    applySatContrast(img, 1.45, 1.15);
    img = mapPixels(img, [](int, int, int &r, int &g, int &b) {
        const double l = luma709(r, g, b) / 255.0;
        const double ws = (1.0 - l) * (1.0 - l);
        const double wh = l * l;
        // 阴影偏蓝紫，高光偏品红
        r = round255(r - 14.0 * ws + 22.0 * wh);
        g = round255(g + 2.0 * ws - 20.0 * wh);
        b = round255(b + 26.0 * ws + 24.0 * wh);
    });
    addBloom(img, 170, std::max(3, std::min(img.width(), img.height()) / 45), 0.45, 1.0, 0.55, 0.95);
    applyVignette(img, 0.25);
    return img;
}

QImage filterDoubleExposure(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const QImage ghost = img.mirrored(true, false);
    QPainter p(&img);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setOpacity(0.55);
    p.setCompositionMode(QPainter::CompositionMode_Screen);
    const QRect target(static_cast<int>(w * 0.10), static_cast<int>(h * 0.06),
                       std::max(1, static_cast<int>(w * 0.82)),
                       std::max(1, static_cast<int>(h * 0.86)));
    p.drawImage(target, ghost);
    p.end();
    applySatContrast(img, 1.05, 1.05);
    applyVignette(img, 0.25);
    return img;
}

QImage filterCinematic709(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        // 柔和高光肩部，模拟电影 Log 转 Rec.709 的压缩感
        const double shoulder = t < 0.8 ? t : 0.8 + 0.2 * std::tanh((t - 0.8) / 0.2);
        const double k = shoulder;
        const double s = 1.0 - t;
        r = 255.0 * (0.045 + 0.87 * k) + 7.0 * k * k;
        g = 255.0 * (0.05 + 0.86 * k) + 3.0 * k * k;
        b = 255.0 * (0.06 + 0.80 * k) + 5.0 * s * s;
    });
    applySatContrast(img, 0.90, 1.06);
    addBloom(img, 205, std::max(2, std::min(img.width(), img.height()) / 55), 0.15, 1.0, 0.93, 0.85);
    applyGrain(img, 2.0, 709);
    return img;
}

QImage filterVivid(const QImage &src)
{
    QImage img = toArgb(src);
    applySatContrast(img, 1.45, 1.12);
    img = unsharp(img, 2, 0.35);
    return img;
}

QImage filterSoft(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int radius = std::max(2, std::min(w, h) / 45);
    const QImage blurred = boxBlurRgb(img, radius, 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = round255(qRed(line[x]) * 0.65 + qRed(bl[x]) * 0.35);
            const int g = round255(qGreen(line[x]) * 0.65 + qGreen(bl[x]) * 0.35);
            const int b = round255(qBlue(line[x]) * 0.65 + qBlue(bl[x]) * 0.35);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    img = withLut(img, [](double t, double &r, double &g, double &b) {
        r = 255.0 * (0.10 + 0.82 * t);
        g = 255.0 * (0.10 + 0.81 * t);
        b = 255.0 * (0.11 + 0.80 * t);
    });
    applySatContrast(img, 0.88, 0.90);
    return img;
}

QImage filterSepia(const QImage &src)
{
    QImage gray = mapPixels(src, [](int, int, int &r, int &g, int &b) {
        const int l = round255(luma709(r, g, b));
        r = g = b = l;
    });
    QImage img = withLut(gray, [](double t, double &r, double &g, double &b) {
        r = 255.0 * (0.07 + 0.88 * t) + 6.0 * t * t;
        g = 255.0 * (0.055 + 0.80 * t) + 3.0 * t * t;
        b = 255.0 * (0.04 + 0.62 * t);
    });
    applyGrain(img, 3.0, 1888);
    applyVignette(img, 0.25);
    return img;
}

QImage filterFilmGrain(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double c = t * t * (3.0 - 2.0 * t);
        const double k = 0.25 * t + 0.75 * c;
        r = 255.0 * (0.04 + 0.92 * k) + 3.0 * k * k;
        g = 255.0 * (0.04 + 0.90 * k) + 2.0 * k * k;
        b = 255.0 * (0.045 + 0.86 * k);
    });
    applySatContrast(img, 0.90, 1.0);
    applyGrain(img, 10.0, 1234);
    applyVignette(img, 0.22);
    return img;
}

QImage filterSoftGrayBW(const QImage &src)
{
    QImage gray = mapPixels(src, [](int, int, int &r, int &g, int &b) {
        const int l = round255(luma709(r, g, b));
        r = g = b = l;
    });
    QImage img = withLut(gray, [](double t, double &r, double &g, double &b) {
        const double s = 1.0 - t;
        r = g = b = 255.0 * (0.14 + 0.78 * t) + 4.0 * s * s;
    });
    addBloom(img, 190, std::max(2, std::min(img.width(), img.height()) / 50), 0.18, 1.0, 1.0, 1.0);
    applyGrain(img, 2.0, 55);
    return img;
}

QImage filterHighContrastBW(const QImage &src)
{
    QImage gray = mapPixels(src, [](int, int, int &r, int &g, int &b) {
        const int l = round255(luma709(r, g, b));
        r = g = b = l;
    });
    QImage img = withLut(gray, [](double t, double &r, double &g, double &b) {
        const double c = t * t * (3.0 - 2.0 * t);
        const double k = 0.15 * t + 0.85 * c;
        r = g = b = 255.0 * k;
    });
    img = unsharp(img, 2, 0.45);
    return img;
}

// ============================ 光学滤镜模拟 ============================

QImage filterCpl(const QImage &src)
{
    QImage img = mapPixels(src, [](int, int, int &r, int &g, int &b) {
        // 蓝色越占优（天空、水面反光）越明显地压暗并提饱和
        const double wgt = clamp01((b - r) / 72.0);
        r = round255(r * (1.0 - 0.22 * wgt));
        g = round255(g * (1.0 - 0.10 * wgt));
        b = round255(b * (1.0 - 0.02 * wgt) + 2.0 * wgt);
    });
    applySatContrast(img, 1.10, 1.06);
    return img;
}

QImage filterNd(const QImage &src)
{
    // ND 减光：线性光整体衰减（约 -1.5 EV），不改变色彩关系
    constexpr double kScale = 0.35;
    LutArray lut{};
    for (int v = 0; v < 256; ++v) {
        const double lin = srgbToLinear(v / 255.0) * kScale;
        const int o = round255(linearToSrgb(lin) * 255.0);
        lut[0][v] = lut[1][v] = lut[2][v] = static_cast<unsigned char>(o);
    }
    return mapPixels(src, [&](int, int, int &r, int &g, int &b) {
        r = lut[0][clamp255(r)];
        g = lut[1][clamp255(g)];
        b = lut[2][clamp255(b)];
    });
}

QImage filterGnd(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const double denom = std::max(1, h - 1);
    // 顶部压暗（约 -1.4 EV），向下平滑过渡到完全不变
    for (int y = 0; y < h; ++y) {
        const double t = y / denom;
        const double k = 1.0 - 0.62 * (1.0 - smoothstep(0.25, 0.75, t));
        const double factor = std::pow(k, 1.0 / 2.2);
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            line[x] = qRgba(round255(qRed(line[x]) * factor),
                            round255(qGreen(line[x]) * factor),
                            round255(qBlue(line[x]) * factor),
                            qAlpha(line[x]));
        }
    }
    return img;
}

QImage filterBlackMist(const QImage &src)
{
    QImage img = withLut(src, [](double t, double &r, double &g, double &b) {
        const double lift = 10.0 * (1.0 - t) * (1.0 - t);
        r = 255.0 * (0.03 + 0.90 * t) + lift;
        g = 255.0 * (0.03 + 0.90 * t) + lift;
        b = 255.0 * (0.03 + 0.89 * t) + lift;
    });
    addBloom(img, 165, std::max(3, std::min(img.width(), img.height()) / 28), 0.75, 1.0, 0.965, 0.90);
    applySatContrast(img, 0.96, 0.95);
    return img;
}

QImage filterWhiteMist(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int radius = std::max(2, std::min(w, h) / 40);
    const QImage blurred = boxBlurRgb(img, radius, 2);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = round255(qRed(line[x]) * 0.58 + qRed(bl[x]) * 0.42);
            const int g = round255(qGreen(line[x]) * 0.58 + qGreen(bl[x]) * 0.42);
            const int b = round255(qBlue(line[x]) * 0.58 + qBlue(bl[x]) * 0.42);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    img = withLut(img, [](double t, double &r, double &g, double &b) {
        r = 255.0 * (0.12 + 0.80 * t);
        g = 255.0 * (0.11 + 0.81 * t);
        b = 255.0 * (0.10 + 0.82 * t);
    });
    applySatContrast(img, 0.86, 0.92);
    addBloom(img, 185, std::max(3, std::min(w, h) / 24), 0.35, 1.0, 1.0, 1.0);
    return img;
}

QImage filterStar(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int sw = std::max(16, w / 2);
    const int sh = std::max(16, h / 2);
    const QImage small = img.scaled(sw, sh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    std::vector<double> hi(static_cast<size_t>(sw) * sh, 0.0);
    for (int y = 0; y < sh; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < sw; ++x) {
            const double l = luma709(qRed(line[x]), qGreen(line[x]), qBlue(line[x]));
            hi[static_cast<size_t>(y) * sw + x] = smoothstep(205.0, 245.0, l);
        }
    }
    const int R = std::max(6, std::min(sw, sh) / 2);

    // 只保留“点状”高光：大片亮天空/白云经过模糊后依然很亮，会被抑制，避免整屏泛白
    QImage hiImg(sw, sh, QImage::Format_ARGB32);
    for (int y = 0; y < sh; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(hiImg.scanLine(y));
        for (int x = 0; x < sw; ++x) {
            const int v = round255(hi[static_cast<size_t>(y) * sw + x] * 255.0);
            line[x] = qRgba(v, v, v, 255);
        }
    }
    const QImage hiBlur = boxBlurRgb(hiImg, std::max(3, R / 2), 2);
    for (int y = 0; y < sh; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(hiBlur.constScanLine(y));
        for (int x = 0; x < sw; ++x) {
            const double local = qRed(line[x]) / 255.0;
            double &v = hi[static_cast<size_t>(y) * sw + x];
            v = clamp01(v - 0.9 * local);
        }
    }

    std::vector<double> spike(static_cast<size_t>(sw) * sh, 0.0);
    const double dirs[4][2] = {
        {1.0, 0.0}, {0.70710678, 0.70710678}, {0.0, 1.0}, {-0.70710678, 0.70710678}
    };
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < sw; ++x) {
            const double hv = hi[static_cast<size_t>(y) * sw + x];
            if (hv < 0.04)
                continue;
            for (int d = 0; d < 4; ++d) {
                for (int sgn = -1; sgn <= 1; sgn += 2) {
                    for (int s = 1; s <= R; ++s) {
                        const int xx = static_cast<int>(std::lround(x + sgn * dirs[d][0] * s));
                        const int yy = static_cast<int>(std::lround(y + sgn * dirs[d][1] * s));
                        if (xx < 0 || yy < 0 || xx >= sw || yy >= sh)
                            break;
                        const double fall = 1.0 - static_cast<double>(s) / (R + 1.0);
                        spike[static_cast<size_t>(yy) * sw + xx] += hv * fall * fall * 0.85;
                    }
                }
            }
        }
    }
    QImage spikeImg(sw, sh, QImage::Format_ARGB32);
    for (int y = 0; y < sh; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(spikeImg.scanLine(y));
        for (int x = 0; x < sw; ++x) {
            const double val = clamp01(spike[static_cast<size_t>(y) * sw + x]) * 255.0;
            line[x] = qRgba(round255(val), round255(val * 0.96), round255(val * 0.88), 255);
        }
    }
    const QImage up = spikeImg.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *sp = reinterpret_cast<const QRgb *>(up.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int r = clamp255(qRed(line[x]) + qRed(sp[x]));
            const int g = clamp255(qGreen(line[x]) + qGreen(sp[x]));
            const int b = clamp255(qBlue(line[x]) + qBlue(sp[x]));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage filterMacro(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    const int radius = std::max(2, std::min(w, h) / 40);
    const QImage blurred = boxBlurRgb(img, radius, 2);
    const double cx = (w - 1) * 0.5;
    const double cy = (h - 1) * 0.5;
    const double maxD = std::sqrt(cx * cx + cy * cy);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const QRgb *bl = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const double dx = x - cx;
            const double dy = y - cy;
            const double d = maxD > 0 ? std::sqrt(dx * dx + dy * dy) / maxD : 0.0;
            const double k = smoothstep(0.18, 0.62, d);
            const int r = round255(qRed(line[x]) * (1.0 - k) + qRed(bl[x]) * k);
            const int g = round255(qGreen(line[x]) * (1.0 - k) + qGreen(bl[x]) * k);
            const int b = round255(qBlue(line[x]) * (1.0 - k) + qBlue(bl[x]) * k);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    applySatContrast(img, 1.10, 1.04);
    applyVignette(img, 0.22);
    return img;
}

// ============================ 特效 ============================

QImage filterHueShift(const QImage &src)
{
    return mapPixels(src, [](int, int, int &r, int &g, int &b) {
        double h = 0.0, s = 0.0, v = 0.0;
        rgbToHsv(r, g, b, h, s, v);
        h += 120.0;
        s = clamp01(s * 1.10);
        double nr = 0.0, ng = 0.0, nb = 0.0;
        hsvToRgb(h, s, v, nr, ng, nb);
        r = round255(nr);
        g = round255(ng);
        b = round255(nb);
    });
}

QImage filterEmboss(const QImage &src)
{
    QImage img = toArgb(src);
    const int w = img.width();
    const int h = img.height();
    std::vector<float> l = lumaVector(img);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const int yA = std::max(0, y - 1);
        const int yB = std::min(h - 1, y + 1);
        for (int x = 0; x < w; ++x) {
            const int xA = std::max(0, x - 1);
            const int xB = std::min(w - 1, x + 1);
            const double d = l[static_cast<size_t>(yA) * w + xA] - l[static_cast<size_t>(yB) * w + xB];
            const int v = round255(128.0 + d * 1.25);
            line[x] = qRgba(v, v, v, qAlpha(line[x]));
        }
    }
    return img;
}

// ============================ 旧版预设 ============================

QImage legacyPreset(const QImage &src, FilterKind kind)
{
    switch (kind) {
    case FilterKind::Warm:     return QImageAPI::warnImage(src, 30);
    case FilterKind::Cool:     return QImageAPI::coolImage(src, 30);
    case FilterKind::OldPhoto: return QImageAPI::oldImage(src);
    case FilterKind::Gray:     return QImageAPI::GrayScaleImage(src);
    case FilterKind::Bilateral:return QImageAPI::QImageD_RunBEEPSHorizontalVertical(src, 0.02, 10);
    case FilterKind::Metal:    return QImageAPI::Metal(src);
    case FilterKind::Inverse:  return QImageAPI::InverseColorImage(src);
    case FilterKind::Laplace:  return QImageAPI::LaplaceSharpen(src);
    case FilterKind::Sobel:    return QImageAPI::SobelEdge(src);
    case FilterKind::Contour:  return QImageAPI::ContourExtraction(src);
    case FilterKind::Binary:   return QImageAPI::Binaryzation(src);
    default:                   return src;
    }
}

bool isLegacyKind(FilterKind kind)
{
    switch (kind) {
    case FilterKind::Warm:
    case FilterKind::Cool:
    case FilterKind::OldPhoto:
    case FilterKind::Gray:
    case FilterKind::Bilateral:
    case FilterKind::Metal:
    case FilterKind::Inverse:
    case FilterKind::Laplace:
    case FilterKind::Sobel:
    case FilterKind::Contour:
    case FilterKind::Binary:
        return true;
    default:
        return false;
    }
}

struct CatalogEntry {
    FilterKind kind;
    const char *name;
    int category;
};

const QList<CatalogEntry> &catalog()
{
    static const QList<CatalogEntry> entries = {
        {FilterKind::None, "原图", FilterLibrary::CatAll},

        // 扫描
        {FilterKind::DocScan, "扫描件·增强", FilterLibrary::CatScan},
        {FilterKind::DocScanBW, "扫描件·黑白", FilterLibrary::CatScan},

        // 人像
        {FilterKind::JapaneseFresh, "日系清透", FilterLibrary::CatPortrait},
        {FilterKind::CreamSkin, "奶油肌", FilterLibrary::CatPortrait},
        {FilterKind::CoolFair, "冷白皮", FilterLibrary::CatPortrait},
        {FilterKind::Bilateral, "磨皮柔焦", FilterLibrary::CatPortrait},

        // 风光
        {FilterKind::TealOrange, "青橙色调", FilterLibrary::CatLandscape},
        {FilterKind::HdrClear, "HDR 通透", FilterLibrary::CatLandscape},
        {FilterKind::Dehaze, "去雾增强", FilterLibrary::CatLandscape},
        {FilterKind::Moody, "暗调氛围", FilterLibrary::CatLandscape},
        {FilterKind::GoldenHour, "日落金辉", FilterLibrary::CatLandscape},

        // 风格 / 胶片
        {FilterKind::Warm, "暖阳胶片", FilterLibrary::CatStyle},
        {FilterKind::Cool, "冷调海风", FilterLibrary::CatStyle},
        {FilterKind::OldPhoto, "老照片", FilterLibrary::CatStyle},
        {FilterKind::HongKongRetro, "港风复古", FilterLibrary::CatStyle},
        {FilterKind::PortraFilm, "胶片·Portra", FilterLibrary::CatStyle},
        {FilterKind::ClassicChrome, "胶片·Chrome", FilterLibrary::CatStyle},
        {FilterKind::LightLeak, "漏光老照片", FilterLibrary::CatStyle},
        {FilterKind::NeonCyber, "霓虹赛博", FilterLibrary::CatStyle},
        {FilterKind::DoubleExposure, "双重曝光", FilterLibrary::CatStyle},
        {FilterKind::Cinematic709, "电影感 709", FilterLibrary::CatStyle},
        {FilterKind::Vivid, "鲜明", FilterLibrary::CatStyle},
        {FilterKind::Soft, "柔和", FilterLibrary::CatStyle},
        {FilterKind::Sepia, "棕褐怀旧", FilterLibrary::CatStyle},
        {FilterKind::FilmGrain, "胶片颗粒", FilterLibrary::CatStyle},

        // 光学滤镜模拟
        {FilterKind::Cpl, "偏振镜 CPL", FilterLibrary::CatOptical},
        {FilterKind::Nd, "减光镜 ND", FilterLibrary::CatOptical},
        {FilterKind::Gnd, "渐变灰 GND", FilterLibrary::CatOptical},
        {FilterKind::BlackMist, "黑柔", FilterLibrary::CatOptical},
        {FilterKind::WhiteMist, "白柔", FilterLibrary::CatOptical},
        {FilterKind::Star, "星光镜", FilterLibrary::CatOptical},
        {FilterKind::Macro, "微距浅景深", FilterLibrary::CatOptical},

        // 特效
        {FilterKind::Metal, "金属质感", FilterLibrary::CatEffect},
        {FilterKind::Inverse, "反色", FilterLibrary::CatEffect},
        {FilterKind::Laplace, "拉普拉斯锐化", FilterLibrary::CatEffect},
        {FilterKind::Sobel, "Sobel 边缘", FilterLibrary::CatEffect},
        {FilterKind::Contour, "轮廓提取", FilterLibrary::CatEffect},
        {FilterKind::Binary, "二值化", FilterLibrary::CatEffect},
        {FilterKind::HueShift, "色相旋转", FilterLibrary::CatEffect},
        {FilterKind::Emboss, "浮雕", FilterLibrary::CatEffect},

        // 黑白
        {FilterKind::Gray, "经典黑白", FilterLibrary::CatMono},
        {FilterKind::SoftGrayBW, "柔灰黑白", FilterLibrary::CatMono},
        {FilterKind::HighContrastBW, "高反差黑白", FilterLibrary::CatMono},
    };
    return entries;
}

} // namespace

namespace FilterLibrary {

QList<FilterKind> kinds()
{
    QList<FilterKind> out;
    for (const auto &e : catalog())
        out.append(e.kind);
    return out;
}

QList<int> categories()
{
    return {CatAll, CatScan, CatPortrait, CatLandscape, CatStyle, CatOptical, CatEffect, CatMono};
}

QString categoryName(int category)
{
    switch (category) {
    case CatAll:       return QStringLiteral("全部");
    case CatScan:      return QStringLiteral("扫描");
    case CatPortrait:  return QStringLiteral("人像");
    case CatLandscape: return QStringLiteral("风光");
    case CatStyle:     return QStringLiteral("风格");
    case CatOptical:   return QStringLiteral("光学");
    case CatEffect:    return QStringLiteral("特效");
    case CatMono:      return QStringLiteral("黑白");
    default:           return QString();
    }
}

int categoryOf(FilterKind kind)
{
    if (kind == FilterKind::Adjust)
        return CatAll;
    for (const auto &e : catalog()) {
        if (e.kind == kind)
            return e.category;
    }
    return CatAll;
}

QList<FilterKind> kindsForCategory(int category)
{
    QList<FilterKind> out;
    for (const auto &e : catalog()) {
        if (category == CatAll || e.category == category)
            out.append(e.kind);
    }
    return out;
}

QString name(FilterKind kind)
{
    if (kind == FilterKind::Adjust)
        return QStringLiteral("基础调整");
    for (const auto &e : catalog()) {
        if (e.kind == kind)
            return QString::fromUtf8(e.name);
    }
    return QString();
}

QImage apply(const QImage &src, FilterKind kind)
{
    if (src.isNull() || kind == FilterKind::None || kind == FilterKind::Adjust)
        return src;
    if (isLegacyKind(kind))
        return legacyPreset(src, kind);

    switch (kind) {
    case FilterKind::DocScan:        return filterDocScan(src);
    case FilterKind::DocScanBW:      return filterDocScanBW(src);
    case FilterKind::JapaneseFresh:  return filterJapaneseFresh(src);
    case FilterKind::CreamSkin:      return filterCreamSkin(src);
    case FilterKind::CoolFair:       return filterCoolFair(src);
    case FilterKind::TealOrange:     return filterTealOrange(src);
    case FilterKind::HdrClear:       return filterHdrClear(src);
    case FilterKind::Dehaze:         return filterDehaze(src);
    case FilterKind::Moody:          return filterMoody(src);
    case FilterKind::GoldenHour:     return filterGoldenHour(src);
    case FilterKind::HongKongRetro:  return filterHongKongRetro(src);
    case FilterKind::PortraFilm:     return filterPortraFilm(src);
    case FilterKind::ClassicChrome:  return filterClassicChrome(src);
    case FilterKind::LightLeak:      return filterLightLeak(src);
    case FilterKind::NeonCyber:      return filterNeonCyber(src);
    case FilterKind::DoubleExposure: return filterDoubleExposure(src);
    case FilterKind::Cinematic709:   return filterCinematic709(src);
    case FilterKind::Vivid:          return filterVivid(src);
    case FilterKind::Soft:           return filterSoft(src);
    case FilterKind::Sepia:          return filterSepia(src);
    case FilterKind::FilmGrain:      return filterFilmGrain(src);
    case FilterKind::Cpl:            return filterCpl(src);
    case FilterKind::Nd:             return filterNd(src);
    case FilterKind::Gnd:            return filterGnd(src);
    case FilterKind::BlackMist:      return filterBlackMist(src);
    case FilterKind::WhiteMist:      return filterWhiteMist(src);
    case FilterKind::Star:           return filterStar(src);
    case FilterKind::Macro:          return filterMacro(src);
    case FilterKind::HueShift:       return filterHueShift(src);
    case FilterKind::Emboss:         return filterEmboss(src);
    case FilterKind::SoftGrayBW:     return filterSoftGrayBW(src);
    case FilterKind::HighContrastBW: return filterHighContrastBW(src);
    default:                         return src;
    }
}

} // namespace FilterLibrary
