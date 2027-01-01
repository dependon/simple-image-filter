/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "migan.h"
#include "aimodels.h"

#include <QByteArray>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <datareader.h>
#include <mat.h>
#include <net.h>

namespace {

constexpr int kNativeTile = 512;

inline uchar byteClamp(float v)
{
    if (!(v > 0.f))
        return 0;
    if (v >= 255.f)
        return 255;
    return static_cast<uchar>(v + 0.5f);
}

inline int clampInt(int v, int lo, int hi)
{
    return std::max(lo, std::min(hi, v));
}

// 瓦片内像素到边缘的羽化权重（0..1）
inline float edgeWeight(int x, int y, int tileSize, int feather)
{
    if (feather <= 0)
        return 1.f;
    const int dx = std::min(x, tileSize - 1 - x);
    const int dy = std::min(y, tileSize - 1 - y);
    const float wx = std::min(1.f, static_cast<float>(dx) / feather);
    const float wy = std::min(1.f, static_cast<float>(dy) / feather);
    return std::min(wx, wy);
}

} // namespace

MiganInpaint &MiganInpaint::instance()
{
    static MiganInpaint inst;
    return inst;
}

MiganInpaint::MiganInpaint() = default;
MiganInpaint::~MiganInpaint() = default;

bool MiganInpaint::ensureLoadedLocked() const
{
    if (m_tried)
        return m_loaded;
    m_tried = true;

    if (!AiModels::available(QStringLiteral("migan512.param"))
        || !AiModels::available(QStringLiteral("migan512.bin"))) {
        m_error = QStringLiteral("缺少内置 MI-GAN 智能消除模型");
        return false;
    }

    bool ok = false;
    m_paramData = AiModels::load(QStringLiteral("migan512.param"), &ok, &m_error);
    if (!ok)
        return false;
    m_binData = AiModels::load(QStringLiteral("migan512.bin"), &ok, &m_error);
    if (!ok)
        return false;

    std::unique_ptr<ncnn::Net> net(new ncnn::Net);
    net->opt.use_vulkan_compute = false;
    net->opt.num_threads = std::clamp(QThread::idealThreadCount(), 1, 8);

    const unsigned char *pmem = reinterpret_cast<const unsigned char *>(m_paramData.constData());
    ncnn::DataReaderFromMemory pdr(pmem, static_cast<size_t>(m_paramData.size()));
    const int pr = net->load_param(pdr);
    if (pr != 0) {
        m_error = QStringLiteral("加载智能消除模型参数失败（%1）").arg(pr);
        return false;
    }
    const unsigned char *bmem = reinterpret_cast<const unsigned char *>(m_binData.constData());
    ncnn::DataReaderFromMemory bdr(bmem, static_cast<size_t>(m_binData.size()));
    const int br = net->load_model(bdr);
    if (br != 0) {
        m_error = QStringLiteral("加载智能消除模型权重失败（%1）").arg(br);
        return false;
    }

    m_net = std::move(net);
    m_error.clear();
    m_loaded = true;
    return true;
}

bool MiganInpaint::isAvailable() const
{
    QMutexLocker locker(&m_mutex);
    return ensureLoadedLocked();
}

QString MiganInpaint::lastError() const
{
    QMutexLocker locker(&m_mutex);
    return m_error;
}

QRect MiganInpaint::maskBounds(const QImage &maskGray)
{
    if (maskGray.isNull() || maskGray.width() <= 0 || maskGray.height() <= 0)
        return QRect();
    const QImage gray = maskGray.format() == QImage::Format_Grayscale8
        ? maskGray
        : maskGray.convertToFormat(QImage::Format_Grayscale8);
    int left = gray.width();
    int top = gray.height();
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < gray.height(); ++y) {
        const uchar *row = gray.constScanLine(y);
        for (int x = 0; x < gray.width(); ++x) {
            if (row[x] == 0)
                continue;
            left = std::min(left, x);
            top = std::min(top, y);
            right = std::max(right, x);
            bottom = std::max(bottom, y);
        }
    }
    if (right < left)
        return QRect();
    return QRect(left, top, right - left + 1, bottom - top + 1);
}

static QRect expandedRoi(const QSize &imageSize, const QRect &bounds, const MiganOptions &opt)
{
    const int context = std::max(0, opt.context);
    return bounds.adjusted(-context, -context, context, context)
        .intersected(QRect(0, 0, imageSize.width(), imageSize.height()));
}

int MiganInpaint::tileCount(const QSize &imageSize, const QRect &bounds, const MiganOptions &opt)
{
    const int tile = std::max(64, std::min(1024, opt.tile));
    const int feather = std::clamp(opt.feather, 0, tile / 2 - 1);
    const int step = std::max(32, tile - 2 * feather);
    if (bounds.isEmpty() || imageSize.isEmpty())
        return 0;
    const QRect roi = expandedRoi(imageSize, bounds, opt);
    if (roi.isEmpty())
        return 0;
    const int x0 = roi.left() - std::max(0, opt.context) - feather;
    const int y0 = roi.top() - std::max(0, opt.context) - feather;
    int nx = 0;
    int ny = 0;
    for (int x = x0; x < roi.right() + feather; x += step)
        ++nx;
    for (int y = y0; y < roi.bottom() + feather; y += step)
        ++ny;
    return nx * ny;
}

MiganResult MiganInpaint::inpaint(const QImage &image, const QImage &maskGray,
                                  const MiganOptions &opt,
                                  const std::function<bool(int, int)> &progress)
{
    MiganResult result;
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        result.error = QStringLiteral("图片为空");
        return result;
    }
    if (maskGray.isNull() || maskGray.size() != image.size()) {
        result.error = QStringLiteral("蒙版尺寸与图片不一致");
        return result;
    }
    // MI-GAN 训练输入为二值 hole 掩膜；画笔产生的软边灰度需阈值化，
    // 否则半透明过渡区会让模型补出门窗等结构伪影。
    const QImage rawGray = maskGray.format() == QImage::Format_Grayscale8
        ? maskGray
        : maskGray.convertToFormat(QImage::Format_Grayscale8);
    QImage gray(rawGray.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < rawGray.height(); ++y) {
        const uchar *srcRow = rawGray.constScanLine(y);
        uchar *dstRow = gray.scanLine(y);
        for (int x = 0; x < rawGray.width(); ++x)
            dstRow[x] = srcRow[x] >= 128 ? 255 : 0;
    }

    const QRect bounds = maskBounds(gray);
    if (bounds.isEmpty()) {
        result.error = QStringLiteral("请先涂抹需要消除的区域");
        return result;
    }

    const int tile = kNativeTile; // 模型固定 512×512
    const int feather = std::clamp(opt.feather, 0, tile / 2 - 1);
    const int step = std::max(32, tile - 2 * feather);
    const int context = std::max(0, opt.context);
    const int maxTiles = std::max(1, opt.maxTiles);
    const QRect roi = expandedRoi(image.size(), bounds, opt);
    if (roi.isEmpty()) {
        result.error = QStringLiteral("可修复区域为空");
        return result;
    }

    const int x0 = roi.left() - context - feather;
    const int y0 = roi.top() - context - feather;
    std::vector<int> xs;
    std::vector<int> ys;
    for (int x = x0; x < roi.right() + feather; x += step)
        xs.push_back(x);
    for (int y = y0; y < roi.bottom() + feather; y += step)
        ys.push_back(y);
    const int total = static_cast<int>(xs.size() * ys.size());
    if (total > maxTiles) {
        result.error = QStringLiteral("修复区域过大（约 %1 块），请先裁剪或缩小涂抹范围").arg(total);
        return result;
    }

    QMutexLocker locker(&m_mutex);
    if (!ensureLoadedLocked()) {
        result.error = m_error.isEmpty() ? QStringLiteral("智能消除模型不可用") : m_error;
        return result;
    }
    if (!m_net) {
        result.error = QStringLiteral("智能消除模型未初始化");
        return result;
    }
    if (opt.threads > 0)
        m_net->opt.num_threads = std::clamp(opt.threads, 1, 16);

    if (progress && !progress(0, total)) {
        result.cancelled = true;
        result.error = QStringLiteral("已取消");
        return result;
    }

    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    const int W = rgb.width();
    const int H = rgb.height();

    // 只累积 ROI 区域，避免大图复制整幅浮点缓冲
    const int rw = roi.width();
    const int rh = roi.height();
    std::vector<float> acc(static_cast<size_t>(rw) * rh * 3, 0.f);
    std::vector<float> wsum(static_cast<size_t>(rw) * rh, 0.f);

    int done = 0;
    for (int ty : ys) {
        for (int tx : xs) {
            // 输入块：超出图像边界处按边缘像素复制；模型 mask 为 255=保留、0=待修复
            ncnn::Mat in0(tile, tile, 3);
            ncnn::Mat in1(tile, tile, 1);
            if (in0.empty() || in1.empty()) {
                result.error = QStringLiteral("分配推理输入内存失败");
                return result;
            }
            float *ch0 = in0.channel(0);
            float *ch1 = in0.channel(1);
            float *ch2 = in0.channel(2);
            float *cm = in1.channel(0);
            for (int sy = 0; sy < tile; ++sy) {
                const int iy = clampInt(ty + sy, 0, H - 1);
                const uchar *srow = rgb.constScanLine(iy);
                const uchar *mrow = gray.constScanLine(iy);
                float *d0 = ch0 + sy * tile;
                float *d1 = ch1 + sy * tile;
                float *d2 = ch2 + sy * tile;
                float *dm = cm + sy * tile;
                for (int sx = 0; sx < tile; ++sx) {
                    const int ix = clampInt(tx + sx, 0, W - 1);
                    d0[sx] = static_cast<float>(srow[ix * 3]);
                    d1[sx] = static_cast<float>(srow[ix * 3 + 1]);
                    d2[sx] = static_cast<float>(srow[ix * 3 + 2]);
                    // 出界像素按“保留”处理，模型不改变外部填充
                    const bool inside = (tx + sx >= 0 && tx + sx < W && ty + sy >= 0 && ty + sy < H);
                    const int wantFill = inside ? mrow[ix] : 0;
                    dm[sx] = static_cast<float>(255 - wantFill);
                }
            }

            // 必须使用 ncnn 自行分配的 Mat（light mode 下直接挂载外部缓冲区会崩溃）
            ncnn::Extractor ex = m_net->create_extractor();
            if (ex.input("in0", in0) != 0 || ex.input("in1", in1) != 0) {
                result.error = QStringLiteral("智能消除模型输入失败");
                return result;
            }
            ncnn::Mat out;
            const int er = ex.extract("out0", out);
            if (er != 0 || out.empty() || out.c != 3 || out.w != tile || out.h != tile) {
                result.error = er != 0
                    ? QStringLiteral("智能消除模型推理失败（%1）").arg(er)
                    : QStringLiteral("智能消除模型输出异常");
                return result;
            }

            const float *o0 = out.channel(0);
            const float *o1 = out.channel(1);
            const float *o2 = out.channel(2);
            const int xFrom = std::max(roi.left(), tx);
            const int xTo = std::min(roi.right(), tx + tile);
            const int yFrom = std::max(roi.top(), ty);
            const int yTo = std::min(roi.bottom(), ty + tile);
            for (int y = yFrom; y < yTo; ++y) {
                const int sy = y - ty;
                const int ry = y - roi.top();
                for (int x = xFrom; x < xTo; ++x) {
                    const int sx = x - tx;
                    const float w = edgeWeight(sx, sy, tile, feather);
                    if (w <= 0.f)
                        continue;
                    const size_t idx = static_cast<size_t>(ry) * rw + (x - roi.left());
                    const size_t oidx = static_cast<size_t>(sy) * tile + sx;
                    acc[idx * 3] += o0[oidx] * w;
                    acc[idx * 3 + 1] += o1[oidx] * w;
                    acc[idx * 3 + 2] += o2[oidx] * w;
                    wsum[idx] += w;
                }
            }

            ++done;
            result.tiles = done;
            if (progress && !progress(done, total)) {
                result.cancelled = true;
                result.error = QStringLiteral("已取消");
                return result;
            }
        }
    }

    // 只回写涂抹区域：ROI 中的上下文像素一律保持原值，避免模型在洞外产生幻觉内容
    QImage outImage = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = roi.top(); y < roi.bottom(); ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(outImage.scanLine(y));
        const uchar *mrow = gray.constScanLine(y);
        const int ry = y - roi.top();
        for (int x = roi.left(); x < roi.right(); ++x) {
            if (mrow[x] == 0)
                continue;
            const size_t idx = static_cast<size_t>(ry) * rw + (x - roi.left());
            const float w = wsum[idx];
            if (w <= 1e-4f)
                continue;
            const QRgb orig = dst[x];
            dst[x] = (orig & 0xff000000u)
                | (static_cast<QRgb>(byteClamp(acc[idx * 3] / w)) << 16)
                | (static_cast<QRgb>(byteClamp(acc[idx * 3 + 1] / w)) << 8)
                | static_cast<QRgb>(byteClamp(acc[idx * 3 + 2] / w));
        }
    }

    result.image = outImage;
    result.ok = !outImage.isNull();
    if (!result.ok)
        result.error = QStringLiteral("生成修复结果失败");
    return result;
}
