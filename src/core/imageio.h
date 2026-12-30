/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 图像导入/导出纯逻辑，供主窗口与单元测试共用。
 */
#ifndef IMAGEIO_H
#define IMAGEIO_H

#include <QImage>
#include <QString>
#include <QStringList>

struct ImageLoadResult {
    QImage image;
    QString error;
    bool ok() const { return !image.isNull(); }
};

struct ExportConfig {
    QString format = QStringLiteral("PNG"); // PNG / JPG / WebP
    int quality = 90;
    bool keepAlpha = true;
};

struct ExportResult {
    bool ok = false;
    QString path;
    QString error;
};

class ImageIO
{
public:
    static const QStringList &supportedExtensions();
    static bool isSupported(const QString &path);
    static ImageLoadResult load(const QString &path, qint64 maxBytes = 100LL * 1024 * 1024);

    static QString defaultExportName(const QString &sourcePath);
    static QString normalizeFileName(const QString &name, const QString &format);
    static QImage prepareForFormat(const QImage &image, const QString &format, bool keepAlpha);
    static ExportResult save(const QImage &image, const QString &dir,
                             const QString &fileName, const ExportConfig &cfg);
};

#endif // IMAGEIO_H
