/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "aimodels.h"

#include <QCryptographicHash>
#include <QFile>

namespace AiModels {

QStringList builtinModels()
{
    return {
        QStringLiteral("docaligner_lcnet100.param"),
        QStringLiteral("docaligner_lcnet100.bin"),
        QStringLiteral("realesr_general_x4v3.param"),
        QStringLiteral("realesr_general_x4v3.bin"),
        QStringLiteral("migan512.param"),
        QStringLiteral("migan512.bin"),
    };
}

QByteArray load(const QString &fileName, bool *ok, QString *error)
{
    if (ok)
        *ok = false;
    if (fileName.isEmpty()) {
        if (error)
            *error = QStringLiteral("模型名为空");
        return QByteArray();
    }
    if (fileName.contains(QLatin1Char('/')) || fileName.contains(QLatin1Char('\\'))
        || fileName.contains(QStringLiteral(".."))) {
        if (error)
            *error = QStringLiteral("非法模型名：%1").arg(fileName);
        return QByteArray();
    }
    QFile f(QStringLiteral(":/models/") + fileName);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("缺少内置模型：%1").arg(fileName);
        return QByteArray();
    }
    const QByteArray data = f.readAll();
    if (data.isEmpty()) {
        if (error)
            *error = QStringLiteral("模型文件为空：%1").arg(fileName);
        return QByteArray();
    }
    if (ok)
        *ok = true;
    return data;
}

bool available(const QString &fileName)
{
    return QFile::exists(QStringLiteral(":/models/") + fileName);
}

QString sha256Hex(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

} // namespace AiModels
