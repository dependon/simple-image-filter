/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "filterpipeline.h"
#include "api/imageapi.h"

#include <QRunnable>

#include <algorithm>
#include <cmath>

namespace {

inline int clamp255(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

QImage applyAdjustments(const QImage &src, const FilterSpec &spec)
{
    if (src.isNull())
        return src;
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    const double bright = spec.brightness * 2.2;
    const double contrast = 1.0 + spec.contrast / 100.0;
    const double sat = 1.0 + spec.saturation / 100.0;
    const double temp = spec.temperature * 0.85;
    const double alphaScale = std::max(0, std::min(100, spec.opacity)) / 100.0;

    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            int r = qRed(p), g = qGreen(p), b = qBlue(p);
            const int a = qAlpha(p);

            // 亮度 + 对比度 + 色温
            r = static_cast<int>((r + bright - 128) * contrast + 128 + temp);
            g = static_cast<int>((g + bright - 128) * contrast + 128 + temp * 0.15);
            b = static_cast<int>((b + bright - 128) * contrast + 128 - temp);

            // 饱和度（按亮度加权，避免改变明暗）
            const double luma = 0.299 * r + 0.587 * g + 0.114 * b;
            r = static_cast<int>(luma + (r - luma) * sat);
            g = static_cast<int>(luma + (g - luma) * sat);
            b = static_cast<int>(luma + (b - luma) * sat);

            line[x] = qRgba(clamp255(r), clamp255(g),
                            clamp255(b), clamp255(static_cast<int>(a * alphaScale)));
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
    const bool hasAdjust = spec.brightness != 0 || spec.contrast != 0 ||
                           spec.saturation != 0 || spec.temperature != 0 ||
                           spec.opacity != 100;
    const bool hasPreset = spec.kind != FilterKind::None;

    QImage work = base;
    if (hasAdjust)
        work = applyAdjustments(work, spec);
    if (hasPreset) {
        const QImage filtered = applyPreset(work, spec.kind);
        work = blend(work, filtered, spec.strength);
    }
    return work;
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
