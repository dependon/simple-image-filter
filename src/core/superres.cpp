/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "superres.h"
#include "aimodels.h"

#include <QByteArray>
#include <QThread>
#include <QtMath>

#include <algorithm>
#include <cmath>

#include <datareader.h>
#include <mat.h>
#include <net.h>

constexpr int SuperRes::kMaxOutputDim;
constexpr qint64 SuperRes::kMaxOutputPixels;

namespace {

constexpr int kNativeScale = 4; // Real-ESRGAN general-x4v3 原生放大倍数

inline uchar toByte(float v)
{
    if (!(v > 0.f))
        return 0; // 同时处理 NaN 与负数
    if (v >= 1.f)
        return 255;
    return static_cast<uchar>(v * 255.f + 0.5f);
}

} // namespace

SuperRes &SuperRes::instance()
{
    static SuperRes inst;
    return inst;
}

SuperRes::SuperRes() = default;

SuperRes::~SuperRes() = default;

bool SuperRes::ensureLoadedLocked() const
{
    if (m_tried)
        return m_loaded;
    m_tried = true;

    if (!AiModels::available(QStringLiteral("realesr_general_x4v3.param"))
        || !AiModels::available(QStringLiteral("realesr_general_x4v3.bin"))) {
        m_error = QStringLiteral("缺少内置 Real-ESRGAN 模型");
        return false;
    }

    bool ok = false;
    m_paramData = AiModels::load(QStringLiteral("realesr_general_x4v3.param"), &ok, &m_error);
    if (!ok)
        return false;
    m_binData = AiModels::load(QStringLiteral("realesr_general_x4v3.bin"), &ok, &m_error);
    if (!ok)
        return false;

    std::unique_ptr<ncnn::Net> net(new ncnn::Net);
    net->opt.use_vulkan_compute = false;
    net->opt.num_threads = std::clamp(QThread::idealThreadCount(), 1, 8);

    const unsigned char *pmem = reinterpret_cast<const unsigned char *>(m_paramData.constData());
    ncnn::DataReaderFromMemory pdr(pmem, static_cast<size_t>(m_paramData.size()));
    const int pr = net->load_param(pdr);
    if (pr != 0) {
        m_error = QStringLiteral("加载超分模型参数失败（%1）").arg(pr);
        return false;
    }
    const unsigned char *bmem = reinterpret_cast<const unsigned char *>(m_binData.constData());
    ncnn::DataReaderFromMemory bdr(bmem, static_cast<size_t>(m_binData.size()));
    const int br = net->load_model(bdr);
    if (br != 0) {
        m_error = QStringLiteral("加载超分模型权重失败（%1）").arg(br);
        return false;
    }

    m_net = std::move(net);
    m_error.clear();
    m_loaded = true;
    return true;
}

bool SuperRes::isAvailable() const
{
    QMutexLocker locker(&m_mutex);
    return ensureLoadedLocked();
}

QString SuperRes::lastError() const
{
    QMutexLocker locker(&m_mutex);
    return m_error;
}

QSize SuperRes::outputSize(const QSize &input, int factor)
{
    if (!input.isValid() || input.isEmpty() || (factor != 2 && factor != 4))
        return QSize();
    return QSize(input.width() * factor, input.height() * factor);
}

bool SuperRes::withinLimits(const QSize &input, int factor, QString *error)
{
    const QSize out = outputSize(input, factor);
    if (out.isEmpty()) {
        if (error)
            *error = QStringLiteral("图片尺寸或放大倍数无效");
        return false;
    }
    if (out.width() > kMaxOutputDim || out.height() > kMaxOutputDim) {
        if (error)
            *error = QStringLiteral("输出 %1 × %2 超过单边上限 %3 px，请先裁剪或降低倍数")
                         .arg(out.width()).arg(out.height()).arg(kMaxOutputDim);
        return false;
    }
    const qint64 pixels = static_cast<qint64>(out.width()) * out.height();
    if (pixels > kMaxOutputPixels) {
        if (error)
            *error = QStringLiteral("输出 %1 × %2 超过总像素上限 %3 万，请先裁剪或降低倍数")
                         .arg(out.width()).arg(out.height()).arg(kMaxOutputPixels / 10000);
        return false;
    }
    return true;
}

SuperResResult SuperRes::upscale(const QImage &image, const SuperResOptions &opt,
                                 const std::function<bool(int, int)> &progress)
{
    SuperResResult result;
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        result.error = QStringLiteral("图片为空");
        return result;
    }
    if (opt.factor != 2 && opt.factor != 4) {
        result.error = QStringLiteral("仅支持 2× 或 4× 放大");
        return result;
    }
    QString limitError;
    if (!withinLimits(image.size(), opt.factor, &limitError)) {
        result.error = limitError;
        return result;
    }

    QMutexLocker locker(&m_mutex);
    if (!ensureLoadedLocked()) {
        result.error = m_error.isEmpty() ? QStringLiteral("超分模型不可用") : m_error;
        return result;
    }
    if (!m_net) {
        result.error = QStringLiteral("超分模型未初始化");
        return result;
    }
    if (opt.threads > 0)
        m_net->opt.num_threads = std::clamp(opt.threads, 1, 16);

    const int W = image.width();
    const int H = image.height();
    const int tile = std::max(32, opt.tile);
    const int pad = std::clamp(opt.pad, 0, 64);
    const int tilesX = (W + tile - 1) / tile;
    const int tilesY = (H + tile - 1) / tile;
    const int totalTiles = tilesX * tilesY;

    if (progress && !progress(0, totalTiles)) {
        result.cancelled = true;
        result.error = QStringLiteral("已取消");
        return result;
    }

    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    QImage x4(W * kNativeScale, H * kNativeScale, QImage::Format_RGB888);

    int done = 0;
    for (int ty = 0; ty < H; ty += tile) {
        const int ty2 = std::min(H, ty + tile);
        const int ch = ty2 - ty;
        for (int tx = 0; tx < W; tx += tile) {
            const int tx2 = std::min(W, tx + tile);
            const int cw = tx2 - tx;

            // 取包含上下文的输入块（图像边界处裁剪，与整图推理的零填充边界一致）
            const int px0 = std::max(0, tx - pad);
            const int py0 = std::max(0, ty - pad);
            const int px1 = std::min(W, tx2 + pad);
            const int py1 = std::min(H, ty2 + pad);
            const int pw = px1 - px0;
            const int ph = py1 - py0;

            ncnn::Mat in(pw, ph, 3);
            if (in.empty()) {
                result.error = QStringLiteral("分配推理输入内存失败");
                return result;
            }
            for (int c = 0; c < 3; ++c) {
                float *dst = in.channel(c);
                for (int y = 0; y < ph; ++y) {
                    const uchar *row = rgb.constScanLine(py0 + y) + px0 * 3;
                    float *drow = dst + y * pw;
                    for (int x = 0; x < pw; ++x)
                        drow[x] = static_cast<float>(row[x * 3 + c]) / 255.f;
                }
            }

            ncnn::Extractor ex = m_net->create_extractor();
            if (ex.input("image", in) != 0) {
                result.error = QStringLiteral("超分模型输入失败");
                return result;
            }
            ncnn::Mat out;
            const int er = ex.extract("upscaled_image", out);
            if (er != 0 || out.empty() || out.c != 3 || out.w != pw * kNativeScale
                || out.h != ph * kNativeScale) {
                result.error = er != 0
                    ? QStringLiteral("超分模型推理失败（%1）").arg(er)
                    : QStringLiteral("超分模型输出尺寸异常");
                return result;
            }

            // 只取块内核心区域，丢弃用于提供上下文的重叠部分
            const int ox = (tx - px0) * kNativeScale;
            const int oy = (ty - py0) * kNativeScale;
            const int cw4 = cw * kNativeScale;
            const int ch4 = ch * kNativeScale;
            for (int c = 0; c < 3; ++c) {
                const float *src = out.channel(c);
                for (int y = 0; y < ch4; ++y) {
                    const float *srow = src + (oy + y) * out.w + ox;
                    uchar *drow = x4.scanLine(ty * kNativeScale + y) + tx * kNativeScale * 3;
                    for (int x = 0; x < cw4; ++x)
                        drow[x * 3 + c] = toByte(srow[x]);
                }
            }

            ++done;
            if (progress && !progress(done, totalTiles)) {
                result.cancelled = true;
                result.error = QStringLiteral("已取消");
                return result;
            }
        }
    }

    QImage outImage;
    if (opt.factor == kNativeScale) {
        outImage = x4.convertToFormat(QImage::Format_ARGB32);
    } else {
        // 2×：先 4× 再面积平均降采样，保留超分细节且避免锯齿
        outImage = x4.scaled(W * opt.factor, H * opt.factor, Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation)
                       .convertToFormat(QImage::Format_ARGB32);
    }

    if (image.hasAlphaChannel()) {
        // 透明通道单独按双线性缩放（不用 QImage::scaled 处理 Grayscale8，避免 Qt 平滑缩放对该格式的异常）
        const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
        const int outW = outImage.width();
        const int outH = outImage.height();
        for (int y = 0; y < outH; ++y) {
            const double sy = std::clamp((y + 0.5) * H / outH - 0.5, 0.0, static_cast<double>(H - 1));
            const int y0 = static_cast<int>(sy);
            const int y1 = std::min(y0 + 1, H - 1);
            const double fy = sy - y0;
            const QRgb *r0 = reinterpret_cast<const QRgb *>(argb.constScanLine(y0));
            const QRgb *r1 = reinterpret_cast<const QRgb *>(argb.constScanLine(y1));
            QRgb *dst = reinterpret_cast<QRgb *>(outImage.scanLine(y));
            for (int x = 0; x < outW; ++x) {
                const double sx = std::clamp((x + 0.5) * W / outW - 0.5, 0.0, static_cast<double>(W - 1));
                const int x0 = static_cast<int>(sx);
                const int x1 = std::min(x0 + 1, W - 1);
                const double fx = sx - x0;
                const double top = qAlpha(r0[x0]) * (1.0 - fx) + qAlpha(r0[x1]) * fx;
                const double bot = qAlpha(r1[x0]) * (1.0 - fx) + qAlpha(r1[x1]) * fx;
                const int a = std::clamp(static_cast<int>(top * (1.0 - fy) + bot * fy + 0.5), 0, 255);
                dst[x] = (dst[x] & 0x00ffffffu) | (static_cast<QRgb>(a) << 24);
            }
        }
    }

    result.image = outImage;
    result.ok = !outImage.isNull();
    if (!result.ok)
        result.error = QStringLiteral("生成输出图像失败");
    return result;
}
