/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "docaligner.h"
#include "aimodels.h"

#include <QByteArray>
#include <QThread>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

#include <datareader.h>
#include <mat.h>
#include <net.h>

namespace {

constexpr int kInputSize = 256;
constexpr int kMaxWorkDim = 1024;
constexpr float kThreshold = 0.3f;

inline float sampleBilinear(const float *src, int sw, int sh, double sx, double sy)
{
    if (sx < 0.0)
        sx = 0.0;
    if (sy < 0.0)
        sy = 0.0;
    if (sx > sw - 1)
        sx = sw - 1;
    if (sy > sh - 1)
        sy = sh - 1;
    const int x0 = static_cast<int>(sx);
    const int y0 = static_cast<int>(sy);
    const int x1 = std::min(x0 + 1, sw - 1);
    const int y1 = std::min(y0 + 1, sh - 1);
    const double dx = sx - x0;
    const double dy = sy - y0;
    const double top = src[y0 * sw + x0] * (1.0 - dx) + src[y0 * sw + x1] * dx;
    const double bot = src[y1 * sw + x0] * (1.0 - dx) + src[y1 * sw + x1] * dx;
    return static_cast<float>(top * (1.0 - dy) + bot * dy);
}

struct Centroid
{
    bool found = false;
    double nx = 0.5;
    double ny = 0.5;
    double area = 0.0;
};

// 将热力图双线性放大到工作分辨率，阈值二值化后取最大 8 连通域质心（归一化坐标）
Centroid largestComponentCentroid(const float *src, int sw, int sh, int tw, int th, float threshold,
                                  float *maxValue)
{
    std::vector<unsigned char> mask(static_cast<size_t>(tw) * th, 0);
    float localMax = 0.f;
    for (int y = 0; y < th; ++y) {
        const double sy = (y + 0.5) * sh / th - 0.5;
        for (int x = 0; x < tw; ++x) {
            const double sx = (x + 0.5) * sw / tw - 0.5;
            const float v = sampleBilinear(src, sw, sh, sx, sy);
            if (v > localMax)
                localMax = v;
            if (v >= threshold)
                mask[static_cast<size_t>(y) * tw + x] = 1;
        }
    }
    if (maxValue && localMax > *maxValue)
        *maxValue = localMax;

    std::vector<int> visited(static_cast<size_t>(tw) * th, 0);
    std::vector<int> stack;
    Centroid best;
    double bestSumX = 0.0;
    double bestSumY = 0.0;
    int bestCount = 0;

    for (int y = 0; y < th; ++y) {
        for (int x = 0; x < tw; ++x) {
            const size_t start = static_cast<size_t>(y) * tw + x;
            if (!mask[start] || visited[start])
                continue;
            stack.clear();
            stack.push_back(static_cast<int>(start));
            visited[start] = 1;
            double sumX = 0.0;
            double sumY = 0.0;
            int count = 0;
            while (!stack.empty()) {
                const int idx = stack.back();
                stack.pop_back();
                const int cx = idx % tw;
                const int cy = idx / tw;
                sumX += cx;
                sumY += cy;
                ++count;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0)
                            continue;
                        const int nx = cx + dx;
                        const int ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= tw || ny >= th)
                            continue;
                        const size_t nidx = static_cast<size_t>(ny) * tw + nx;
                        if (!mask[nidx] || visited[nidx])
                            continue;
                        visited[nidx] = 1;
                        stack.push_back(static_cast<int>(nidx));
                    }
                }
            }
            if (count > bestCount) {
                bestCount = count;
                bestSumX = sumX;
                bestSumY = sumY;
            }
        }
    }

    if (bestCount <= 0)
        return best;
    best.found = true;
    best.area = static_cast<double>(bestCount) / (static_cast<double>(tw) * th);
    best.nx = (bestSumX / bestCount + 0.5) / tw;
    best.ny = (bestSumY / bestCount + 0.5) / th;
    return best;
}

double polygonArea(const QPolygonF &poly)
{
    double area = 0.0;
    const int n = poly.size();
    for (int i = 0; i < n; ++i) {
        const QPointF &a = poly.at(i);
        const QPointF &b = poly.at((i + 1) % n);
        area += a.x() * b.y() - b.x() * a.y();
    }
    return area * 0.5;
}

bool isConvexQuad(const QPolygonF &poly)
{
    if (poly.size() != 4)
        return false;
    double sign = 0.0;
    for (int i = 0; i < 4; ++i) {
        const QPointF a = poly.at(i);
        const QPointF b = poly.at((i + 1) % 4);
        const QPointF c = poly.at((i + 2) % 4);
        const double cross = (b.x() - a.x()) * (c.y() - b.y()) - (b.y() - a.y()) * (c.x() - b.x());
        if (std::fabs(cross) < 1e-9)
            return false;
        if (sign == 0.0)
            sign = cross;
        else if ((cross > 0.0) != (sign > 0.0))
            return false;
    }
    return true;
}

} // namespace

DocQuadResult docQuadFromHeatmaps(const float *const channels[4], int heatW, int heatH,
                                  const QSize &imageSize, float threshold)
{
    DocQuadResult result;
    if (!channels || heatW <= 0 || heatH <= 0 || imageSize.isEmpty()) {
        result.error = QStringLiteral("热力图或图像尺寸无效");
        return result;
    }
    for (int c = 0; c < 4; ++c) {
        if (!channels[c]) {
            result.error = QStringLiteral("热力图通道缺失");
            return result;
        }
    }

    const int maxDim = std::max(imageSize.width(), imageSize.height());
    const double scale = maxDim > kMaxWorkDim ? static_cast<double>(kMaxWorkDim) / maxDim : 1.0;
    const int tw = std::max(8, qRound(imageSize.width() * scale));
    const int th = std::max(8, qRound(imageSize.height() * scale));

    float confidence = 0.f;
    QPolygonF quad;
    static const QString cornerNames[4] = {
        QStringLiteral("左上"), QStringLiteral("右上"), QStringLiteral("右下"), QStringLiteral("左下")
    };
    for (int c = 0; c < 4; ++c) {
        const Centroid cen = largestComponentCentroid(channels[c], heatW, heatH, tw, th, threshold,
                                                      &confidence);
        if (!cen.found || cen.area < 0.0005) {
            result.error = QStringLiteral("未检测到%1角点").arg(cornerNames[c]);
            return result;
        }
        quad << QPointF(std::clamp(cen.nx, 0.0, 1.0), std::clamp(cen.ny, 0.0, 1.0));
    }

    const double area = polygonArea(quad);
    if (area < 0.01 || !isConvexQuad(quad)) {
        result.error = QStringLiteral("检测到的边框不完整或不是有效四边形");
        return result;
    }

    result.valid = true;
    result.quad = quad;
    result.confidence = confidence;
    return result;
}

DocAligner &DocAligner::instance()
{
    static DocAligner inst;
    return inst;
}

DocAligner::DocAligner() = default;

DocAligner::~DocAligner()
{
    // 先释放 ncnn 网络（其权重可能引用 m_binData 内存），再释放字节数组
    m_net.reset();
}

bool DocAligner::ensureLoadedLocked() const
{
    if (m_tried)
        return m_loaded;
    m_tried = true;

    if (!AiModels::available(QStringLiteral("docaligner_lcnet100.param"))
        || !AiModels::available(QStringLiteral("docaligner_lcnet100.bin"))) {
        m_error = QStringLiteral("缺少内置 DocAligner 模型");
        return false;
    }

    bool ok = false;
    m_paramData = AiModels::load(QStringLiteral("docaligner_lcnet100.param"), &ok, &m_error);
    if (!ok)
        return false;
    m_binData = AiModels::load(QStringLiteral("docaligner_lcnet100.bin"), &ok, &m_error);
    if (!ok)
        return false;

    std::unique_ptr<ncnn::Net> net(new ncnn::Net);
    net->opt.use_vulkan_compute = false;
    net->opt.num_threads = std::clamp(QThread::idealThreadCount(), 1, 4);

    const unsigned char *pmem = reinterpret_cast<const unsigned char *>(m_paramData.constData());
    ncnn::DataReaderFromMemory pdr(pmem, static_cast<size_t>(m_paramData.size()));
    const int pr = net->load_param(pdr);
    if (pr != 0) {
        m_error = QStringLiteral("加载模型参数失败（%1）").arg(pr);
        return false;
    }
    const unsigned char *bmem = reinterpret_cast<const unsigned char *>(m_binData.constData());
    ncnn::DataReaderFromMemory bdr(bmem, static_cast<size_t>(m_binData.size()));
    const int br = net->load_model(bdr);
    if (br != 0) {
        m_error = QStringLiteral("加载模型权重失败（%1）").arg(br);
        return false;
    }

    m_net = std::move(net);
    m_error.clear();
    m_loaded = true;
    return true;
}

bool DocAligner::isAvailable() const
{
    QMutexLocker locker(&m_mutex);
    return ensureLoadedLocked();
}

QString DocAligner::lastError() const
{
    QMutexLocker locker(&m_mutex);
    return m_error;
}

DocQuadResult DocAligner::detect(const QImage &image) const
{
    DocQuadResult result;
    if (image.isNull()) {
        result.error = QStringLiteral("图片为空");
        return result;
    }

    QMutexLocker locker(&m_mutex);
    if (!ensureLoadedLocked()) {
        result.error = m_error.isEmpty() ? QStringLiteral("模型不可用") : m_error;
        return result;
    }
    if (!m_net) {
        result.error = QStringLiteral("模型未初始化");
        return result;
    }

    // 预处理：RGB 双线性缩放到 256×256（与 DocAligner 官方 cv2 INTER_LINEAR 一致：无均值方差，仅 /255）
    const QImage src = image.convertToFormat(QImage::Format_RGB888);
    const int sw = src.width();
    const int sh = src.height();
    auto sampleCh = [&src, sw, sh](int ch, double sx, double sy) -> float {
        if (sx < 0.0) sx = 0.0;
        if (sy < 0.0) sy = 0.0;
        if (sx > sw - 1) sx = sw - 1;
        if (sy > sh - 1) sy = sh - 1;
        const int x0 = static_cast<int>(sx);
        const int y0 = static_cast<int>(sy);
        const int x1 = std::min(x0 + 1, sw - 1);
        const int y1 = std::min(y0 + 1, sh - 1);
        const double dx = sx - x0;
        const double dy = sy - y0;
        const uchar *r0 = src.constScanLine(y0);
        const uchar *r1 = src.constScanLine(y1);
        const double top = r0[x0 * 3 + ch] * (1.0 - dx) + r0[x1 * 3 + ch] * dx;
        const double bot = r1[x0 * 3 + ch] * (1.0 - dx) + r1[x1 * 3 + ch] * dx;
        return static_cast<float>((top * (1.0 - dy) + bot * dy) / 255.0);
    };

    ncnn::Mat in(kInputSize, kInputSize, 3);
    if (in.empty()) {
        result.error = QStringLiteral("分配输入内存失败");
        return result;
    }
    float *c0 = in.channel(0);
    float *c1 = in.channel(1);
    float *c2 = in.channel(2);
    for (int y = 0; y < kInputSize; ++y) {
        const double sy = (y + 0.5) * sh / kInputSize - 0.5;
        for (int x = 0; x < kInputSize; ++x) {
            const double sx = (x + 0.5) * sw / kInputSize - 0.5;
            const int idx = y * kInputSize + x;
            c0[idx] = sampleCh(0, sx, sy);
            c1[idx] = sampleCh(1, sx, sy);
            c2[idx] = sampleCh(2, sx, sy);
        }
    }

    ncnn::Extractor ex = m_net->create_extractor();
    if (ex.input("img", in) != 0) {
        result.error = QStringLiteral("模型输入失败");
        return result;
    }
    ncnn::Mat out;
    if (ex.extract("heatmap", out) != 0 || out.empty()) {
        result.error = QStringLiteral("模型推理失败");
        return result;
    }
    if (out.c < 4 || out.w <= 0 || out.h <= 0 || out.elemsize != sizeof(float)) {
        result.error = QStringLiteral("模型输出格式异常");
        return result;
    }

    const float *chans[4] = {
        out.channel(0), out.channel(1), out.channel(2), out.channel(3)
    };
    result = docQuadFromHeatmaps(chans, out.w, out.h, image.size(), kThreshold);
    return result;
}
