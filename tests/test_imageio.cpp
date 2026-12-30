/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/imageio.h"
#include "testhelpers.h"

#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QFile>

class TestImageIO : public QObject
{
    Q_OBJECT
private slots:
    void extensionsAndDetection();
    void loadSuccessAndFailures();
    void filenameHelpers();
    void prepareForFormat();
    void saveRoundTrip();
};

void TestImageIO::extensionsAndDetection()
{
    QVERIFY(ImageIO::supportedExtensions().contains(QStringLiteral("png")));
    QVERIFY(ImageIO::supportedExtensions().contains(QStringLiteral("jpg")));
    QVERIFY(ImageIO::supportedExtensions().contains(QStringLiteral("webp")));
    QVERIFY(ImageIO::isSupported(QStringLiteral("a/b/Photo.PNG")));
    QVERIFY(ImageIO::isSupported(QStringLiteral("photo.jpeg")));
    QVERIFY(!ImageIO::isSupported(QStringLiteral("readme.txt")));
}

void TestImageIO::loadSuccessAndFailures()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString good = TestHelpers::writePng(dir.filePath(QStringLiteral("good.png")),
                                               TestHelpers::makeImage(40, 30));
    QVERIFY(!good.isEmpty());
    const ImageLoadResult ok = ImageIO::load(good);
    QVERIFY(ok.ok());
    QCOMPARE(ok.image.size(), QSize(40, 30));
    QCOMPARE(ok.image.format(), QImage::Format_ARGB32);

    QVERIFY(!ImageIO::load(dir.filePath(QStringLiteral("missing.png"))).ok());
    QVERIFY(!ImageIO::load(dir.filePath(QStringLiteral("note.txt"))).ok());
    QVERIFY(!ImageIO::load(good, 10).ok());

    const QString bad = dir.filePath(QStringLiteral("bad.png"));
    QFile f(bad);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("not a png");
    f.close();
    QVERIFY(!ImageIO::load(bad).ok());
}

void TestImageIO::filenameHelpers()
{
    QCOMPARE(ImageIO::defaultExportName(QStringLiteral("/tmp/sunset.jpg")),
             QStringLiteral("sunset_已编辑"));
    QCOMPARE(ImageIO::defaultExportName(QString()), QStringLiteral("未命名图片_已编辑"));
    QCOMPARE(ImageIO::normalizeFileName(QStringLiteral("a"), QStringLiteral("PNG")),
             QStringLiteral("a.png"));
    QCOMPARE(ImageIO::normalizeFileName(QStringLiteral("a.PNG"), QStringLiteral("png")),
             QStringLiteral("a.PNG"));
    QCOMPARE(ImageIO::normalizeFileName(QStringLiteral("a.jpg"), QStringLiteral("PNG")),
             QStringLiteral("a.jpg.png"));
    QVERIFY(ImageIO::normalizeFileName(QStringLiteral("  "), QStringLiteral("PNG")).isEmpty());
}

void TestImageIO::prepareForFormat()
{
    QImage img(10, 10, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    img.setPixel(5, 5, qRgba(200, 100, 50, 255));
    const QImage alpha = ImageIO::prepareForFormat(img, QStringLiteral("PNG"), true);
    QCOMPARE(qAlpha(alpha.pixel(0, 0)), 0);
    const QImage noAlpha = ImageIO::prepareForFormat(img, QStringLiteral("PNG"), false);
    QCOMPARE(qAlpha(noAlpha.pixel(0, 0)), 255);
    const QImage jpg = ImageIO::prepareForFormat(img, QStringLiteral("JPG"), true);
    QCOMPARE(qAlpha(jpg.pixel(0, 0)), 255);
    QCOMPARE(qRed(jpg.pixel(5, 5)), 200);
}

void TestImageIO::saveRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QImage img = TestHelpers::makeImage(32, 24);

    for (const QString &fmt : {QStringLiteral("PNG"), QStringLiteral("JPG"), QStringLiteral("WebP")}) {
        ExportConfig cfg;
        cfg.format = fmt;
        cfg.quality = 85;
        cfg.keepAlpha = (fmt != QLatin1String("JPG"));
        const ExportResult res = ImageIO::save(img, dir.path(), QStringLiteral("out_") + fmt, cfg);
        QVERIFY2(res.ok, qPrintable(res.error));
        QVERIFY(QFile::exists(res.path));
        const ImageLoadResult loaded = ImageIO::load(res.path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        QCOMPARE(loaded.image.size(), img.size());
        if (fmt == QLatin1String("PNG"))
            QCOMPARE(qAlpha(loaded.image.pixel(0, 0)), 128);
    }
    ExportConfig bad;
    bad.format = QStringLiteral("PNG");
    QVERIFY(!ImageIO::save(QImage(), dir.path(), QStringLiteral("empty.png"), bad).ok);
    QVERIFY(!ImageIO::save(img, dir.path(), QStringLiteral("  "), bad).ok);
}

QObject *g_tImageIO = new TestImageIO();
#include "test_imageio.moc"
