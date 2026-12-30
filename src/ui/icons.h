/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 统一线性图标：由 SVG 路径按状态着色生成，保证深浅态颜色一致。
 */
#ifndef UI_ICONS_H
#define UI_ICONS_H

#include <QIcon>
#include <QColor>
#include <QString>

namespace ui {
QIcon icon(const QString &name, const QColor &color = QColor("#A6AEBC"));
QString svgData(const QString &name, const QColor &color = QColor("#A6AEBC"));
} // namespace ui

#endif // UI_ICONS_H
