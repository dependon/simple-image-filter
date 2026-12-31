/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "filterpipeline.h"
#include "api/imageapi.h"

#include <QRunnable>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

inline int clamp255(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

inline double clamp01(double v)
{
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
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

// 基础调整：白平衡/曝光在线性光空间做（更接近相机成像），对比度在感知空间绕中灰缩放，
// 饱和度按 Rec.709 亮度混合，透明度只缩放 alpha。全部参数为默认值时严格返回原图。
QImage applyAdjustments(const QImage &src, const FilterSpec &spec)
{
    if (src.isNull())
        return src;
    const int brightness = std::max(-100, std::min(100, spec.brightness));
    const int contrast = std::max(-100, std::min(100, spec.contrast));
    const int saturation = std::max(-100, std::min(100, spec.saturation));
    const int temperature = std::max(-100, std::min(100, spec.temperature));
    const int opacity = std::max(0, std::min(100, spec.opacity));
    if (brightness == 0 && contrast == 0 && saturation == 0 && temperature == 0 && opacity == 100)
        return src;

    QImage img = src.convertToFormat(QImage::Format_ARGB32);

    // 1) 线性光阶段：色温增益 + 曝光，按通道预计算 256 级 LUT
    const bool toneStage = (brightness != 0 || temperature != 0);
    std::array<std::array<float, 256>, 3> toneLut{};
    if (toneStage) {
        const double t = temperature / 100.0;
        double rGain = 1.0 + 0.35 * t;
        double gGain = 1.0 + 0.03 * t; // 轻微偏绿，暖光更自然
        double bGain = 1.0 - 0.35 * t;
        // 按 Rec.709 亮度归一化白平衡增益，避免调色温同时明显改变整体明暗
        const double lumaGain = 0.2126 * rGain + 0.7152 * gGain + 0.0722 * bGain;
        if (lumaGain > 1e-6) {
            rGain /= lumaGain;
            gGain /= lumaGain;
            bGain /= lumaGain;
        }
        // 亮度滑块按曝光档位：±100 对应约 ±0.9 EV，过渡更自然
        const double exposure = std::pow(2.0, brightness / 100.0 * 0.9);
        const double gains[3] = {rGain * exposure, gGain * exposure, bGain * exposure};
        for (int ch = 0; ch < 3; ++ch) {
            for (int v = 0; v < 256; ++v) {
                const double lin = srgbToLinear(v / 255.0) * gains[ch];
                toneLut[ch][v] = static_cast<float>(linearToSrgb(lin) * 255.0);
            }
        }
    } else {
        for (int ch = 0; ch < 3; ++ch)
            for (int v = 0; v < 256; ++v)
                toneLut[ch][v] = static_cast<float>(v);
    }

    // 2) 感知空间阶段：对比度绕中灰缩放、按 Rec.709 亮度混合饱和度
    const double contrastSlope = contrast == 0 ? 1.0
        : (contrast > 0 ? 1.0 + 0.85 * contrast / 100.0 : 1.0 + 0.9 * contrast / 100.0);
    const double satFactor = 1.0 + saturation / 100.0;
    const double pivot = 127.5;
    const double alphaScale = opacity / 100.0;

    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            double r = toneLut[0][qRed(p)];
            double g = toneLut[1][qGreen(p)];
            double b = toneLut[2][qBlue(p)];

            if (contrast != 0) {
                r = std::max(0.0, std::min(255.0, pivot + (r - pivot) * contrastSlope));
                g = std::max(0.0, std::min(255.0, pivot + (g - pivot) * contrastSlope));
                b = std::max(0.0, std::min(255.0, pivot + (b - pivot) * contrastSlope));
            }
            if (saturation != 0) {
                const double luma = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                r = luma + (r - luma) * satFactor;
                g = luma + (g - luma) * satFactor;
                b = luma + (b - luma) * satFactor;
            }

            int a = qAlpha(p);
            if (opacity != 100)
                a = static_cast<int>(std::lround(a * alphaScale));
            line[x] = qRgba(clamp255(static_cast<int>(std::lround(r))),
                            clamp255(static_cast<int>(std::lround(g))),
                            clamp255(static_cast<int>(std::lround(b))),
                            clamp255(a));
        }
    }
    return img;
}

QImage applyPreset(const QImage &src, FilterKind kind)
{
    switch (kind) {
    case FilterKind::Warm:           return QImageAPI::warnImage(src, 30);
    case FilterKind::Cool:           return QImageAPI::coolImage(src, 30);
    case FilterKind::OldPhoto:       return QImageAPI::oldImage(src);
    case FilterKind::Gray:           return QImageAPI::GrayScaleImage(src);
    case FilterKind::Bilateral:      return QImageAPI::QImageD_RunBEEPSHorizontalVertical(src, 0.02, 10);
    case FilterKind::Metal:          return QImageAPI::Metal(src);
    case FilterKind::Inverse:        return QImageAPI::InverseColorImage(src);
    case FilterKind::Laplace:        return QImageAPI::LaplaceSharpen(src);
    case FilterKind::Sobel:          return QImageAPI::SobelEdge(src);
    case FilterKind::Contour:        return QImageAPI::ContourExtraction(src);
    case FilterKind::Binary:         return QImageAPI::Binaryzation(src);
    default:                         return src;
    }
}

QImage blend(const QImage &base, const QImage &effect, int strength)
{
    if (effect.isNull() || strength >= 100)
        return effect;
    if (strength <= 0)
        return base;

    QImage dst = base.convertToFormat(QImage::Format_ARGB32);
    QImage src = effect.convertToFormat(QImage::Format_ARGB32);
    if (dst.size() != src.size())
        src = src.scaled(dst.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    const double w = strength / 100.0;
    const int lw = dst.width(), lh = dst.height();
    for (int y = 0; y < lh; ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(dst.scanLine(y));
        const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        for (int x = 0; x < lw; ++x) {
            const int r = static_cast<int>(qRed(d[x]) * (1 - w) + qRed(s[x]) * w);
            const int g = static_cast<int>(qGreen(d[x]) * (1 - w) + qGreen(s[x]) * w);
            const int b = static_cast<int>(qBlue(d[x]) * (1 - w) + qBlue(s[x]) * w);
            const int a = static_cast<int>(qAlpha(d[x]) * (1 - w) + qAlpha(s[x]) * w);
            d[x] = qRgba(clamp255(r), clamp255(g),
                         clamp255(b), clamp255(a));
        }
    }
    return dst;
}

class FilterTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    FilterTask(int taskId, const QImage &base, const FilterSpec &spec)
        : m_taskId(taskId), m_base(base), m_spec(spec)
    {
        setAutoDelete(true);
    }

    void run() override
    {
        const QImage result = FilterPipeline::applySync(m_base, m_spec);
        // 直接发信号：队列连接会跨线程安全投递并拷贝 QImage，避免捕获已自动释放的 this
        emit finished(m_taskId, result);
    }

signals:
    void finished(int taskId, const QImage &image);

private:
    int m_taskId;
    QImage m_base;
    FilterSpec m_spec;
};

} // namespace

#include "filterpipeline.moc"

FilterPipeline *FilterPipeline::instance()
{
    static FilterPipeline obj;
    return &obj;
}

FilterPipeline::FilterPipeline(QObject *parent)
    : QObject(parent)
{
    // 独立线程池，不修改 QThreadPool::globalInstance()
    m_pool.setMaxThreadCount(1);
}

int FilterPipeline::request(const QImage &base, const FilterSpec &spec)
{
    const int id = ++m_taskCounter;
    m_latestTask = id;
    auto *task = new FilterTask(id, base, spec);
    connect(task, &FilterTask::finished, this, &FilterPipeline::onTaskFinished,
            Qt::QueuedConnection);
    m_pool.start(task);
    emitRunning();
    return id;
}

void FilterPipeline::cancelPending()
{
    // 令所有已提交但未完成的任务失效（其 id 均小于新的 m_latestTask）
    m_latestTask = ++m_taskCounter;
    emitRunning();
}

void FilterPipeline::onTaskFinished(int taskId, const QImage &image)
{
    if (taskId == m_latestTask.load() && !image.isNull())
        emit resultReady(taskId, image);
    emitRunning();
}

void FilterPipeline::emitRunning()
{
    emit runningChanged(m_pool.activeThreadCount() > 0);
}

QImage FilterPipeline::applySync(const QImage &base, const FilterSpec &spec)
{
    if (base.isNull())
        return base;
    if (isNeutral(spec))
        return base;

    QImage work = base;
    const bool hasAdjust = spec.brightness != 0 || spec.contrast != 0 ||
                           spec.saturation != 0 || spec.temperature != 0 ||
                           spec.opacity != 100;
    const bool hasPreset = spec.kind != FilterKind::None;

    if (hasAdjust)
        work = applyAdjustments(work, spec);
    if (hasPreset) {
        const QImage filtered = applyPreset(work, spec.kind);
        work = blend(work, filtered, spec.strength);
    }
    return work;
}

bool FilterPipeline::isNeutral(const FilterSpec &spec)
{
    return spec.kind == FilterKind::None &&
           spec.brightness == 0 && spec.contrast == 0 &&
           spec.saturation == 0 && spec.temperature == 0 &&
           spec.opacity == 100;
}

QString FilterPipeline::filterName(FilterKind kind)
{
    switch (kind) {
    case FilterKind::None:      return QStringLiteral("原图");
    case FilterKind::Warm:      return QStringLiteral("暖阳胶片");
    case FilterKind::Cool:      return QStringLiteral("冷调海风");
    case FilterKind::OldPhoto:  return QStringLiteral("老照片");
    case FilterKind::Gray:      return QStringLiteral("经典黑白");
    case FilterKind::Bilateral: return QStringLiteral("磨皮柔焦");
    case FilterKind::Metal:     return QStringLiteral("金属质感");
    case FilterKind::Inverse:   return QStringLiteral("反色");
    case FilterKind::Laplace:   return QStringLiteral("拉普拉斯锐化");
    case FilterKind::Sobel:     return QStringLiteral("Sobel 边缘");
    case FilterKind::Contour:   return QStringLiteral("轮廓提取");
    case FilterKind::Binary:    return QStringLiteral("二值化");
    case FilterKind::Adjust:    return QStringLiteral("基础调整");
    }
    return QString();
}
