/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 内置 AI 模型资源管理：模型文件编译进 Qt 资源（:/models/...），按名称读取并校验。
 */
#ifndef CORE_AIMODELS_H
#define CORE_AIMODELS_H

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace AiModels {

// 内置模型名（资源文件名，不含目录）
QStringList builtinModels();

// 读取内置模型/参数文件（如 "docaligner_lcnet100.param"）；失败返回空并写入 error
QByteArray load(const QString &fileName, bool *ok = nullptr, QString *error = nullptr);

// 内置模型是否齐全
bool available(const QString &fileName);

// 计算资源文件的 SHA-256（十六进制小写）
QString sha256Hex(const QByteArray &data);

} // namespace AiModels

#endif // CORE_AIMODELS_H
