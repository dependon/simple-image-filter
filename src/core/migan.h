/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * AI 智能消除：内置 MI-GAN 512（Places2）ncnn 模型，本地 CPU 推理。
 * 输入为原图与灰度蒙版（255 = 待消除区域），按 512×512 瓦片推理并羽化合成；
 * 未涂抹区域逐像素保持原值，支持进度回调与取消。
 */
#ifndef CORE_MIGAN_H
#define CORE_MIGAN_H

#include <QImage>
#include <QMutex>
#include <QRect>
#include <QString>

#include <functional>
#include <memory>

namespace ncnn {
class Net;
}

struct MiganOptions
{
    int context = 64;   // 掩膜外接框外扩的上下文像素（给模型提供周围纹理）
    int tile = 512;     // 模型输入边长，固定 512
    int feather = 32;   // 瓦片边缘羽化宽度
    int threads = 0;    // 0 = 自动（最多 8 线程）
    int maxTiles = 64;  // 单次最多推理瓦片数，避免超大蒙版占用过多内存/时间
};

struct MiganResult
{
    bool ok = false;
    bool cancelled = false;
    QImage image;
    QString error;
    int tiles = 0;
};

class MiganInpaint
{
public:
    static MiganInpaint &instance();
    ~MiganInpaint();

    bool isAvailable() const;
    QString lastError() const;

    // 计算灰度蒙版中待修复区域的外接框（阈值 > 0），无涂鸦时返回空矩形
    static QRect maskBounds(const QImage &maskGray);
    // 预估需要推理的瓦片数量（用于界面提示）
    static int tileCount(const QSize &imageSize, const QRect &bounds,
                         const MiganOptions &opt = MiganOptions());

    // progress(done, total) 返回 false 表示取消（每块结束后检查）
    MiganResult inpaint(const QImage &image, const QImage &maskGray,
                        const MiganOptions &opt = MiganOptions(),
                        const std::function<bool(int, int)> &progress = std::function<bool(int, int)>());

private:
    MiganInpaint();
    MiganInpaint(const MiganInpaint &) = delete;
    MiganInpaint &operator=(const MiganInpaint &) = delete;

    bool ensureLoadedLocked() const;

    mutable QMutex m_mutex;
    mutable bool m_tried = false;
    mutable bool m_loaded = false;
    mutable QString m_error;
    mutable QByteArray m_paramData;
    mutable QByteArray m_binData;
    mutable std::unique_ptr<ncnn::Net> m_net;
};

#endif // CORE_MIGAN_H
