/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 设计 Token 与全局 QSS：对应 design/simple-image-filter-redesign.html 的 F05 画板。
 */
#ifndef UI_THEME_H
#define UI_THEME_H

#include <QColor>
#include <QString>

namespace theme {
constexpr const char *BgApp      = "#181A1F";
constexpr const char *BgPanel    = "#20232A";
constexpr const char *BgElev     = "#272B33";
constexpr const char *BgHover    = "#313640";
constexpr const char *BgCanvas   = "#131519";
constexpr const char *Border     = "#353B46";
constexpr const char *BorderSoft = "#2A2F38";
constexpr const char *Text1      = "#EEF0F4";
constexpr const char *Text2      = "#A6AEBC";
constexpr const char *Text3      = "#717A89";
constexpr const char *Accent     = "#4C8DF6";
constexpr const char *AccentDim  = "#2B4E86";
constexpr const char *AccentSoft = "#2A3D5C";
constexpr const char *Ok         = "#35C47C";
constexpr const char *Warn       = "#F2B13A";
constexpr const char *Err        = "#EE6464";

QColor accentColor();
QColor text2Color();
QColor text3Color();
QColor borderColor();
QString qss();
} // namespace theme

#endif // UI_THEME_H
