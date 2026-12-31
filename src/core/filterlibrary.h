/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 滤镜库：统一登记所有内置滤镜预设（分类、名称、算法实现）。
 * 早期版本只有 12 个预设，现已扩充为扫描件 / 人像 / 风光 / 风格 / 光学模拟 / 特效 / 黑白
 * 七大类；界面、缩略图、导出命名与单元测试都从这里读取同一份目录，避免多处硬编码。
 */
#ifndef CORE_FILTERLIBRARY_H
#define CORE_FILTERLIBRARY_H

#include <QImage>
#include <QList>
#include <QString>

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
    Adjust,
    SoftGrayBW,
    HighContrastBW,

    // 文档扫描
    DocScan = 20,
    DocScanBW,

    // 人像
    JapaneseFresh = 30,
    CreamSkin,
    CoolFair,

    // 风光
    TealOrange = 40,
    HdrClear,
    Dehaze,
    Moody,
    GoldenHour,

    // 风格 / 胶片 / 氛围
    HongKongRetro = 50,
    PortraFilm,
    ClassicChrome,
    LightLeak,
    NeonCyber,
    DoubleExposure,
    Cinematic709,
    Vivid,
    Soft,
    Sepia,
    FilmGrain,

    // 光学滤镜的数字模拟
    Cpl = 70,
    Nd,
    Gnd,
    BlackMist,
    WhiteMist,
    Star,
    Macro,

    // 特效
    HueShift = 80,
    Emboss
};

namespace FilterLibrary {

enum Category {
    CatAll = 0,
    CatScan = 1,
    CatPortrait = 2,
    CatLandscape = 3,
    CatStyle = 4,
    CatOptical = 5,
    CatEffect = 6,
    CatMono = 7
};

// 所有可选预设（含「原图」None，不含仅作标签用的 Adjust），顺序即界面展示顺序
QList<FilterKind> kinds();
// 某个分类下的预设；CatAll 返回全部，含「原图」
QList<FilterKind> kindsForCategory(int category);
int categoryOf(FilterKind kind);
QString categoryName(int category);
QList<int> categories();
QString name(FilterKind kind);
QImage apply(const QImage &src, FilterKind kind);

} // namespace FilterLibrary

#endif // CORE_FILTERLIBRARY_H
