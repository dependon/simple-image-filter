/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 局部编辑内核：蒙版（画笔由界面层维护 / 线性渐变 / 径向渐变）、局部效果混合、
 * 污点修复与内容识别消除、四点透视校正。全部函数只依赖 QImage，便于单元测试。
 */
#ifndef CORE_LOCALEDIT_H
#define CORE_LOCALEDIT_H

#include <QImage>
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSize>
#include <QString>

namespace LocalEdit {

enum class LocalEffect {
    Blur = 0,
    Mosaic,
    ExposureUp,
    ExposureDown,
    Saturate,
    Desaturate,
    Warm,
    Cool,
    Sharpen,
    BlackWhite
};

QList<LocalEffect> effects();
QString effectName(LocalEffect effect);

// 蒙版统一为 Format_Grayscale8，白色（255）表示完全应用效果
QImage linearMask(const QSize &size, const QPointF &startN, const QPointF &endN, bool invert = false);
QImage radialMask(const QSize &size, const QRectF &rectN, double feather, bool invert = false);
QImage invertMask(const QImage &gray);
// 把界面里用白色画笔绘制的 ARGB 蒙版（看 alpha）转成灰度蒙版
QImage alphaToMask(const QImage &argb);
QImage scaleMask(const QImage &gray, const QSize &size);

// 根据强度生成整幅效果层（不套蒙版）
QImage effectLayer(const QImage &base, LocalEffect effect, int strength);
// 按蒙版与不透明度把效果层混合回原图；蒙版为 0 的像素逐像素保持原值
QImage blendMasked(const QImage &base, const QImage &effect, const QImage &mask, int strength);
QImage applyLocal(const QImage &base, const QImage &mask, LocalEffect effect, int strength);

enum class RepairMode { Heal, ContentAware, AiInpaint };
QString repairName(RepairMode mode);
QImage repair(const QImage &base, const QImage &maskGray, RepairMode mode);

// quadN 为归一化坐标（0~1），顺序：左上、右上、右下、左下
QSize perspectiveOutputSize(const QSize &sourceSize, const QPolygonF &quadN);
QImage perspectiveWarp(const QImage &base, const QPolygonF &quadN, const QSize &outputSize);

} // namespace LocalEdit

#endif // CORE_LOCALEDIT_H
