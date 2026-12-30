/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "imageio.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>

namespace {

QString normalizeFormat(const QString &format)
{
    const QString f = format.trimmed().toUpper();
    if (f == QLatin1String("JPEG")) return QStringLiteral("JPG");
    return f;
}

} // namespace

const QStringList &ImageIO::supportedExtensions()
{
    static const QStringList exts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("tif"),
        QStringLiteral("tiff"), QStringLiteral("gif"), QStringLiteral("ico")
    };
    return exts;
}

bool ImageIO::isSupported(const QString &path)
{
    return supportedExtensions().contains(QFileInfo(path).suffix().toLower());
}

ImageLoadResult ImageIO::load(const QString &path, qint64 maxBytes)
{
    ImageLoadResult res;
    const QFileInfo fi(path);
    if (path.isEmpty() || !fi.exists() || !fi.isFile()) {
        res.error = QStringLiteral("找不到文件：%1").arg(fi.fileName());
        return res;
    }
    if (maxBytes > 0 && fi.size() > maxBytes) {
        res.error = QStringLiteral("图片超过大小上限");
        return res;
    }
    if (!isSupported(path)) {
        res.error = QStringLiteral("不支持的文件格式");
        return res;
    }
    QImageReader reader(path);
    if (!reader.canRead()) {
        res.error = QStringLiteral("无法读取该文件，请确认图片格式受支持");
        return res;
    }
    QImage img = reader.read();
    if (img.isNull()) {
        res.error = QStringLiteral("图片解码失败：%1").arg(reader.errorString());
        return res;
    }
    res.image = img.convertToFormat(QImage::Format_ARGB32);
    return res;
}

QString ImageIO::defaultExportName(const QString &sourcePath)
{
    const QString base = sourcePath.isEmpty() ? QStringLiteral("未命名图片")
                                              : QFileInfo(sourcePath).completeBaseName();
    return base + QStringLiteral("_已编辑");
}

QString ImageIO::normalizeFileName(const QString &name, const QString &format)
{
    QString fileName = name.trimmed();
    if (fileName.isEmpty()) return QString();
    const QString ext = QStringLiteral(".") + normalizeFormat(format).toLower();
    if (!fileName.endsWith(ext, Qt::CaseInsensitive))
        fileName += ext;
    return fileName;
}

QImage ImageIO::prepareForFormat(const QImage &image, const QString &format, bool keepAlpha)
{
    if (image.isNull()) return image;
    const QString fmt = normalizeFormat(format);
    if (fmt != QLatin1String("JPG") && keepAlpha)
        return image.convertToFormat(QImage::Format_ARGB32);
    QImage bg(image.size(), QImage::Format_ARGB32);
    bg.fill(Qt::white);
    QPainter p(&bg);
    p.drawImage(0, 0, image);
    p.end();
    return bg;
}

ExportResult ImageIO::save(const QImage &image, const QString &dir,
                           const QString &fileName, const ExportConfig &cfg)
{
    ExportResult res;
    if (image.isNull()) {
        res.error = QStringLiteral("没有可导出的图片");
        return res;
    }
    const QString fmt = normalizeFormat(cfg.format);
    const QString normalized = normalizeFileName(fileName, fmt);
    if (normalized.isEmpty()) {
        res.error = QStringLiteral("请输入文件名");
        return res;
    }
    const QString cleanDir = dir.trimmed().isEmpty() ? QStringLiteral(".") : dir;
    QDir().mkpath(cleanDir);
    const QString outPath = QDir(cleanDir).absoluteFilePath(normalized);
    QImageWriter writer(outPath, fmt.toUtf8());
    if (cfg.quality >= 0)
        writer.setQuality(cfg.quality);
    const QImage out = prepareForFormat(image, fmt, cfg.keepAlpha);
    if (!writer.write(out)) {
        res.error = QStringLiteral("导出失败：%1").arg(writer.errorString());
        return res;
    }
    res.ok = true;
    res.path = outPath;
    return res;
}
