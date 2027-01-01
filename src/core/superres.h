/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * AI 超清放大：内置 Real-ESRGAN general-x4v3（SRVGGNetCompact）ncnn 模型，
 * 本地 CPU 分块推理，4× 原生放大；2× 由 4× 结果高质量降采样得到。
 */
#ifndef CORE_SUPERRES_H
#define CORE_SUPERRES_H

#include <QImage>
#include <QMutex>
#include <QSize>
#include <QString>

#include <functional>
#include <memory>

namespace ncnn {
class Net;
}

struct SuperResOptions
{
    int factor = 4;   // 输出倍数：2 或 4
    int tile = 192;   // 每块输入边长（图像像素）
    int pad = 16;     // 块间上下文重叠（图像像素），用于消除拼接痕迹
    int threads = 0;  // 0 = 自动（按 CPU 核心数，最多 8）
};

struct SuperResResult
{
    bool ok = false;
    bool cancelled = false;
    QImage image;
    QString error;
};

class SuperRes
{
public:
    // 输出尺寸上限：单边 12000 px、总像素 4000 万
    static constexpr int kMaxOutputDim = 12000;
    static constexpr qint64 kMaxOutputPixels = 40000000;

    static SuperRes &instance();
    ~SuperRes();

    // 模型是否可用（首次调用会从资源加载并校验）
    bool isAvailable() const;
    QString lastError() const;

    // 按倍数计算输出尺寸 / 校验是否超出上限
    static QSize outputSize(const QSize &input, int factor);
    static bool withinLimits(const QSize &input, int factor, QString *error = nullptr);

    // 分块推理；progress(done, total) 返回 false 表示取消（可在任意一块结束后取消）
    SuperResResult upscale(const QImage &image, const SuperResOptions &opt = SuperResOptions(),
                           const std::function<bool(int, int)> &progress = std::function<bool(int, int)>());

private:
    SuperRes();
    SuperRes(const SuperRes &) = delete;
    SuperRes &operator=(const SuperRes &) = delete;

    bool ensureLoadedLocked() const;

    mutable QMutex m_mutex;
    mutable bool m_tried = false;
    mutable bool m_loaded = false;
    mutable QString m_error;
    mutable QByteArray m_paramData;
    mutable QByteArray m_binData;
    mutable std::unique_ptr<ncnn::Net> m_net;
};

#endif // CORE_SUPERRES_H
