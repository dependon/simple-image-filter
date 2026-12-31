/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * DocAligner（lcnet100）文档四角自动检测：ncnn 本地推理，输出归一化四角
 * （左上、右上、右下、左下），可直接预填到透视校正视图中。
 */
#ifndef CORE_DOCALIGNER_H
#define CORE_DOCALIGNER_H

#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QPointF>
#include <QPolygonF>
#include <QSize>
#include <QString>

#include <memory>

namespace ncnn {
class Net;
}

struct DocQuadResult
{
    bool valid = false;
    QPolygonF quad;          // 归一化坐标 [0,1]，顺序：左上、右上、右下、左下
    float confidence = 0.f;  // 热力图最大响应
    QString error;
};

// 纯后处理：4 通道热力图（每通道 heatW*heatH，已 Sigmoid）→ 归一化四角
DocQuadResult docQuadFromHeatmaps(const float *const channels[4], int heatW, int heatH,
                                  const QSize &imageSize, float threshold = 0.3f);

class DocAligner
{
public:
    static DocAligner &instance();

    ~DocAligner();

    // 模型是否已成功加载（首次调用会加载资源，失败后缓存失败原因）
    bool isAvailable() const;
    QString lastError() const;

    // 检测文档四角；无有效结果时 valid=false 且 error 给出原因
    DocQuadResult detect(const QImage &image) const;

private:
    DocAligner();
    DocAligner(const DocAligner &) = delete;
    DocAligner &operator=(const DocAligner &) = delete;

    bool ensureLoadedLocked() const;

    mutable QMutex m_mutex;
    mutable bool m_tried = false;
    mutable bool m_loaded = false;
    mutable QString m_error;
    mutable QByteArray m_paramData;
    mutable QByteArray m_binData;
    mutable std::unique_ptr<ncnn::Net> m_net;
};

#endif // CORE_DOCALIGNER_H
