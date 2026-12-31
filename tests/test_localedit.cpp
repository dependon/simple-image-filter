/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/localedit.h"
#include "testhelpers.h"

#include <QtTest/QtTest>

class TestLocalEdit : public QObject
{
    Q_OBJECT
private slots:
    void linearMaskGradientAndInvert();
    void radialMaskShape();
    void localEffectsRespectMask();
    void localEffectsAllKindsBehave();
    void healRepairsSpot();
    void contentAwareRemovesObject();
    void perspectiveWarpMapsQuad();
};

void TestLocalEdit::linearMaskGradientAndInvert()
{
    const QSize size(100, 20);
    const QImage mask = LocalEdit::linearMask(size, QPointF(0.1, 0.0), QPointF(0.9, 0.0));
    QCOMPARE(mask.size(), size);
    QCOMPARE(mask.format(), QImage::Format_Grayscale8);
    QCOMPARE(qGray(mask.pixel(2, 10)), 0);
    QCOMPARE(qGray(mask.pixel(98, 10)), 255);
    const int mid = qGray(mask.pixel(50, 10));
    QVERIFY2(mid > 90 && mid < 165, qPrintable(QString::number(mid)));

    const QImage inv = LocalEdit::linearMask(size, QPointF(0.1, 0.0), QPointF(0.9, 0.0), true);
    QCOMPARE(qGray(inv.pixel(2, 10)), 255);
    QCOMPARE(qGray(inv.pixel(98, 10)), 0);
    QVERIFY(std::abs(qGray(inv.pixel(50, 10)) + qGray(mask.pixel(50, 10)) - 255) <= 1);

    const QImage invert2 = LocalEdit::invertMask(mask);
    QCOMPARE(qGray(invert2.pixel(50, 10)), qGray(inv.pixel(50, 10)));
}

void TestLocalEdit::radialMaskShape()
{
    const QSize size(120, 80);
    const QRectF rectN(0.25, 0.25, 0.5, 0.5);
    const QImage mask = LocalEdit::radialMask(size, rectN, 40.0);
    QCOMPARE(mask.size(), size);
    QCOMPARE(qGray(mask.pixel(60, 40)), 255);   // 中心
    QCOMPARE(qGray(mask.pixel(2, 2)), 0);       // 椭圆外
    const int edge = qGray(mask.pixel(60 + 28, 40));
    QVERIFY2(edge > 0 && edge < 255, qPrintable(QString::number(edge)));

    const QImage inv = LocalEdit::radialMask(size, rectN, 40.0, true);
    QCOMPARE(qGray(inv.pixel(60, 40)), 0);
    QCOMPARE(qGray(inv.pixel(2, 2)), 255);
}

static QImage stripedImage(int w, int h)
{
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int v = ((x / 2 + y / 2) % 2 == 0) ? 235 : 25;
            img.setPixelColor(x, y, QColor(v, v, v));
        }
    return img;
}

void TestLocalEdit::localEffectsRespectMask()
{
    const QImage base = stripedImage(120, 60);
    QImage halfMask(120, 60, QImage::Format_Grayscale8);
    halfMask.fill(0);
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 60; ++x)
            halfMask.scanLine(y)[x] = 255;

    const QImage blurred = LocalEdit::applyLocal(base, halfMask, LocalEdit::LocalEffect::Blur, 100);
    QCOMPARE(blurred.size(), base.size());
    // 右半边未受蒙版影响，必须逐像素等于原图
    for (int y = 0; y < 60; y += 3)
        for (int x = 62; x < 120; x += 3)
            QCOMPARE(blurred.pixel(x, y), base.pixel(x, y));
    // 左半边条纹被模糊，相邻像素差异变小
    QVERIFY(blurred.pixel(30, 30) != base.pixel(30, 30));

    const QImage mosaic = LocalEdit::applyLocal(base, halfMask, LocalEdit::LocalEffect::Mosaic, 100);
    QCOMPARE(mosaic.pixel(100, 30), base.pixel(100, 30));
    QVERIFY(mosaic.pixel(30, 30) != base.pixel(30, 30));

    // 强度 0 直接返回原图
    QCOMPARE(LocalEdit::applyLocal(base, halfMask, LocalEdit::LocalEffect::Blur, 0), base);
}

void TestLocalEdit::localEffectsAllKindsBehave()
{
    const QImage base = TestHelpers::makeImage(64, 48);
    QImage fullMask(64, 48, QImage::Format_Grayscale8);
    fullMask.fill(255);

    for (LocalEdit::LocalEffect fx : LocalEdit::effects()) {
        const QImage out = LocalEdit::applyLocal(base, fullMask, fx, 70);
        QVERIFY2(!out.isNull(), qPrintable(LocalEdit::effectName(fx)));
        QCOMPARE(out.size(), base.size());
        QVERIFY2(out != base, qPrintable(LocalEdit::effectName(fx)));
    }

    const double baseLuma = TestHelpers::averageLuma(base);
    QVERIFY(TestHelpers::averageLuma(LocalEdit::applyLocal(base, fullMask, LocalEdit::LocalEffect::ExposureUp, 80)) > baseLuma + 8.0);
    QVERIFY(TestHelpers::averageLuma(LocalEdit::applyLocal(base, fullMask, LocalEdit::LocalEffect::ExposureDown, 80)) < baseLuma - 8.0);

    const QImage bw = LocalEdit::applyLocal(base, fullMask, LocalEdit::LocalEffect::BlackWhite, 100);
    for (int y = 0; y < bw.height(); y += 5)
        for (int x = 0; x < bw.width(); x += 5) {
            const QRgb p = bw.pixel(x, y);
            QCOMPARE(qRed(p), qGreen(p));
            QCOMPARE(qGreen(p), qBlue(p));
        }
}

void TestLocalEdit::healRepairsSpot()
{
    const int w = 80, h = 60;
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int v = 100 + x; // 横向渐变，便于检验填充是否平滑
            img.setPixelColor(x, y, QColor(v, v, v));
        }
    const int sx = 35, sy = 25, sw = 10, sh = 10;
    for (int y = sy; y < sy + sh; ++y)
        for (int x = sx; x < sx + sw; ++x)
            img.setPixelColor(x, y, QColor(10, 10, 10));

    QImage mask(w, h, QImage::Format_Grayscale8);
    mask.fill(0);
    for (int y = sy - 1; y <= sy + sh; ++y)
        for (int x = sx - 1; x <= sx + sw; ++x)
            mask.scanLine(y)[x] = 255;

    const QImage repaired = LocalEdit::repair(img, mask, LocalEdit::RepairMode::Heal);
    QCOMPARE(repaired.size(), img.size());
    // 斑点中心恢复为接近周围渐变的亮度
    const int center = qGray(repaired.pixel(sx + sw / 2, sy + sh / 2));
    QVERIFY2(std::abs(center - (100 + sx + sw / 2)) < 12,
             qPrintable(QStringLiteral("center=%1 expect~%2").arg(center).arg(100 + sx + sw / 2)));
    // 蒙版外的像素保持不变
    QCOMPARE(repaired.pixel(5, 5), img.pixel(5, 5));
    QCOMPARE(repaired.pixel(70, 50), img.pixel(70, 50));

    // 空蒙版等于原图
    QImage emptyMask(w, h, QImage::Format_Grayscale8);
    emptyMask.fill(0);
    QCOMPARE(LocalEdit::repair(img, emptyMask, LocalEdit::RepairMode::Heal), img);
}

void TestLocalEdit::contentAwareRemovesObject()
{
    const int w = 96, h = 96;
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            // 有纹理的灰绿色背景
            const int base = 90 + ((x / 5 + y / 5) % 2) * 35;
            img.setPixelColor(x, y, QColor(base, base + 15, base - 5));
        }
    }
    const int ox = 40, oy = 40, ow = 16, oh = 16;
    for (int y = oy; y < oy + oh; ++y)
        for (int x = ox; x < ox + ow; ++x)
            img.setPixelColor(x, y, QColor(220, 40, 30));

    QImage mask(w, h, QImage::Format_Grayscale8);
    mask.fill(0);
    for (int y = oy - 2; y < oy + oh + 2; ++y)
        for (int x = ox - 2; x < ox + ow + 2; ++x)
            mask.scanLine(y)[x] = 255;

    const QImage out = LocalEdit::repair(img, mask, LocalEdit::RepairMode::ContentAware);
    QCOMPARE(out.size(), img.size());
    // 被消除区域不再有红色物体，且不出现未定义空洞
    for (int y = oy; y < oy + oh; ++y) {
        for (int x = ox; x < ox + ow; ++x) {
            const QColor c = out.pixelColor(x, y);
            QVERIFY2(c.red() - c.green() < 45,
                     qPrintable(QStringLiteral("(%1,%2)=%3,%4,%5").arg(x).arg(y).arg(c.red()).arg(c.green()).arg(c.blue())));
        }
    }
    // 蒙版外不变
    QCOMPARE(out.pixel(5, 5), img.pixel(5, 5));
    QCOMPARE(out.pixel(90, 90), img.pixel(90, 90));

    // 空蒙版等于原图
    QImage emptyMask(w, h, QImage::Format_Grayscale8);
    emptyMask.fill(0);
    QCOMPARE(LocalEdit::repair(img, emptyMask, LocalEdit::RepairMode::ContentAware), img);
}

void TestLocalEdit::perspectiveWarpMapsQuad()
{
    const int w = 100, h = 80;
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            QColor c;
            if (x < w / 2 && y < h / 2) c = QColor(230, 30, 30);       // 左上红
            else if (x >= w / 2 && y < h / 2) c = QColor(30, 220, 30); // 右上绿
            else if (x >= w / 2) c = QColor(30, 40, 230);              // 右下蓝
            else c = QColor(230, 210, 30);                              // 左下黄
            img.setPixelColor(x, y, c);
        }
    }

    QPolygonF full;
    full << QPointF(0, 0) << QPointF(1, 0) << QPointF(1, 1) << QPointF(0, 1);
    const QSize outSize = LocalEdit::perspectiveOutputSize(img.size(), full);
    QCOMPARE(outSize, QSize(100, 80));
    const QImage identity = LocalEdit::perspectiveWarp(img, full, outSize);
    QCOMPARE(identity.size(), QSize(100, 80));
    QVERIFY(identity.pixelColor(8, 8).red() > 180);
    QVERIFY(identity.pixelColor(92, 8).green() > 180);
    QVERIFY(identity.pixelColor(92, 72).blue() > 180);
    QVERIFY(identity.pixelColor(8, 72).red() > 180 && identity.pixelColor(8, 72).green() > 150);

    // 梯形：四角内收，输出尺寸应明显缩小
    QPolygonF trap;
    trap << QPointF(0.10, 0.10) << QPointF(0.90, 0.20) << QPointF(0.85, 0.90) << QPointF(0.15, 0.85);
    const QSize trapSize = LocalEdit::perspectiveOutputSize(img.size(), trap);
    QVERIFY(trapSize.width() > 50 && trapSize.width() < 95);
    QVERIFY(trapSize.height() > 40 && trapSize.height() < 80);
    const QImage warped = LocalEdit::perspectiveWarp(img, trap, trapSize);
    QCOMPARE(warped.size(), trapSize);
    // 四个角附近应分别是红、绿、蓝、黄
    QVERIFY(warped.pixelColor(4, 4).red() > 150);
    QVERIFY(warped.pixelColor(trapSize.width() - 5, 4).green() > 150);
    QVERIFY(warped.pixelColor(trapSize.width() - 5, trapSize.height() - 5).blue() > 150);
    QVERIFY(warped.pixelColor(4, trapSize.height() - 5).red() > 150);
}

QObject *g_tLocalEdit = new TestLocalEdit();
#include "test_localedit.moc"
