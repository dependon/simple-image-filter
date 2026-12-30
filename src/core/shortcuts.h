/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 快捷键单一数据源：主窗口绑定与帮助面板均读取此处，避免文档与实际不一致。
 */
#ifndef SHORTCUTS_H
#define SHORTCUTS_H

#include <QList>
#include <QString>

namespace Shortcuts {
constexpr const char *Open       = "Ctrl+O";
constexpr const char *Paste      = "Ctrl+V";
constexpr const char *Undo       = "Ctrl+Z";
constexpr const char *Redo       = "Ctrl+Shift+Z";
constexpr const char *RedoAlt    = "Ctrl+Y";
constexpr const char *Reset      = "Ctrl+E";
constexpr const char *Export     = "Ctrl+S";
constexpr const char *ZoomIn     = "Ctrl+=";
constexpr const char *ZoomOut    = "Ctrl+-";
constexpr const char *FitWindow  = "Ctrl+0";
constexpr const char *ActualSize = "Ctrl+1";
constexpr const char *RotateLeft = "Ctrl+Left";
constexpr const char *RotateRight= "Ctrl+Right";
constexpr const char *Compare    = "Space";
constexpr const char *Help       = "F1";
constexpr const char *Quit       = "Ctrl+Q";

struct Entry {
    QString group;
    QString name;
    QString key;
};

inline QList<Entry> all()
{
    const auto k = [](const char *s) { return QString::fromLatin1(s); };
    return {
        {QStringLiteral("文件"), QStringLiteral("打开图片"), k(Open)},
        {QStringLiteral("文件"), QStringLiteral("粘贴剪贴板图片"), k(Paste)},
        {QStringLiteral("文件"), QStringLiteral("导出图片"), k(Export)},
        {QStringLiteral("文件"), QStringLiteral("退出"), k(Quit)},
        {QStringLiteral("编辑"), QStringLiteral("撤销"), k(Undo)},
        {QStringLiteral("编辑"), QStringLiteral("重做"), k(Redo) + QStringLiteral(" / ") + k(RedoAlt)},
        {QStringLiteral("编辑"), QStringLiteral("恢复原图"), k(Reset)},
        {QStringLiteral("编辑"), QStringLiteral("左转 / 右转 90°"),
         k(RotateLeft) + QStringLiteral(" / ") + k(RotateRight)},
        {QStringLiteral("视图"), QStringLiteral("放大 / 缩小"),
         k(ZoomIn) + QStringLiteral(" / ") + k(ZoomOut)},
        {QStringLiteral("视图"), QStringLiteral("适应窗口 / 100%"),
         k(FitWindow) + QStringLiteral(" / ") + k(ActualSize)},
        {QStringLiteral("视图"), QStringLiteral("按住对比原图"), k(Compare)},
        {QStringLiteral("帮助"), QStringLiteral("快捷键与帮助"), k(Help)},
    };
}
} // namespace Shortcuts

#endif // SHORTCUTS_H
