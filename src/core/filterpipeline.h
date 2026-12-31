/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 滤镜管线：独立工作线程池，按任务编号仲裁，只接受最新请求的结果；
 * 所有预览都基于「已提交图像」计算，避免连续拖动滑杆导致效果层层叠加。
 */
#ifndef FILTERPIPELINE_H
#define FILTERPIPELINE_H

#include <QImage>
#include <QMetaType>
#include <QObject>
#include <QThreadPool>
#include <atomic>
#include <functional>

enum class FilterKind {
    None = 0,
    Warm,
    Cool,
    OldPhoto,
    Gray,
    Bilateral,
    Metal,
    Inverse,
    Laplace,
    Sobel,
    Contour,
    Binary,
    Adjust
};

struct FilterSpec {
    FilterKind kind = FilterKind::None;
    int brightness = 0;   // -100 ~ 100
    int contrast = 0;     // -100 ~ 100
    int saturation = 0;   // -100 ~ 100
    int temperature = 0;  // -100 ~ 100
    int opacity = 100;    // 0 ~ 100
    int strength = 100;   // 0 ~ 100，预设滤镜混合强度
};

Q_DECLARE_METATYPE(FilterSpec)

class FilterPipeline : public QObject
{
    Q_OBJECT
public:
    static FilterPipeline *instance();

    // 提交异步滤镜请求；返回一个单调递增的任务编号
    int request(const QImage &base, const FilterSpec &spec);
    // 令尚未返回的任务失效（例如切换图片、撤销时）
    void cancelPending();
    int pendingCount() const { return m_pool.activeThreadCount(); }
    bool isRunning() const { return m_pool.activeThreadCount() > 0; }

    // 同步计算小图，供属性面板生成滤镜缩略图
    static QImage applySync(const QImage &base, const FilterSpec &spec);
    static QString filterName(FilterKind kind);
    static bool isNeutral(const FilterSpec &spec);

signals:
    void resultReady(int taskId, const QImage &image);
    void runningChanged(bool running);

private:
    explicit FilterPipeline(QObject *parent = nullptr);
    void onTaskFinished(int taskId, const QImage &image);
    void emitRunning();

    QThreadPool m_pool;
    std::atomic<int> m_taskCounter{0};
    std::atomic<int> m_latestTask{0};
};

#endif // FILTERPIPELINE_H
