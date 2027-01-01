/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/aimodels.h"
#include "core/migan.h"
#include "ui/localdialogs.h"
#include "ui/localviews.h"

#include <QComboBox>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <QtTest/QtTest>

#include <cmath>

namespace {

QImage makeSceneWithObject()
{
    QImage img(160, 120, QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            // 带轻微纹理的浅灰背景
            const int v = 170 + ((x / 8 + y / 8) % 2 == 0 ? 12 : -12);
            img.setPixelColor(x, y, QColor(v, v, v - 6));
        }
    }
    // 中央红色物体
    for (int y = 42; y < 78; ++y)
        for (int x = 58; x < 102; ++x)
            img.setPixelColor(x, y, QColor(225, 38, 30));
    return img;
}

QImage makeObjectMask(const QSize &size)
{
    QImage mask(size, QImage::Format_Grayscale8);
    mask.fill(0);
    for (int y = 38; y < 82; ++y)
        for (int x = 54; x < 106; ++x)
            mask.scanLine(y)[x] = 255;
    return mask;
}

double redExcess(const QImage &img, const QRect &r)
{
    double sum = 0.0;
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        for (int x = r.left(); x <= r.right(); ++x) {
            const QColor c = img.pixelColor(x, y);
            sum += c.red() - (c.green() + c.blue()) / 2.0;
            ++n;
        }
    }
    return n > 0 ? sum / n : 0.0;
}

// 复现「消除后变成门窗」的场景：简单天空/草地背景上的红色气球 + 软边涂抹蒙版
QImage makeSkyBalloonScene()
{
    QImage img(512, 512, QImage::Format_ARGB32);
    QPainter p(&img);
    QLinearGradient sky(0, 0, 0, 340);
    sky.setColorAt(0, QColor(174, 210, 238));
    sky.setColorAt(0.65, QColor(216, 232, 244));
    sky.setColorAt(1, QColor(238, 240, 236));
    p.fillRect(0, 0, 512, 340, sky);
    QLinearGradient lawn(0, 332, 0, 512);
    lawn.setColorAt(0, QColor(144, 178, 114));
    lawn.setColorAt(1, QColor(104, 144, 84));
    p.fillRect(0, 332, 512, 180, lawn);
    QRadialGradient balloon(240, 190, 110);
    balloon.setColorAt(0, QColor(255, 118, 116));
    balloon.setColorAt(0.55, QColor(224, 48, 56));
    balloon.setColorAt(1, QColor(156, 20, 30));
    p.setPen(QColor(130, 22, 30));
    p.setBrush(balloon);
    p.drawEllipse(194, 130, 92, 120);
    p.end();
    return img;
}

QImage makeSoftRectMask(const QSize &size)
{
    QImage blur(size, QImage::Format_Grayscale8);
    blur.fill(0);
    {
        QPainter p(&blur);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawRoundedRect(186, 112, 108, 176, 24, 24);
    }
    // 模拟宽软边画笔留下的灰度过渡带（旧实现直接送入模型会补出门窗）
    QImage soft = blur;
    for (int y = 0; y < size.height(); ++y) {
        uchar *row = soft.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            int sum = 0, n = 0;
            for (int dy = -14; dy <= 14; dy += 4) {
                for (int dx = -14; dx <= 14; dx += 4) {
                    const int sx = x + dx, sy = y + dy;
                    if (sx >= 0 && sx < size.width() && sy >= 0 && sy < size.height()) {
                        sum += blur.constScanLine(sy)[sx];
                        ++n;
                    }
                }
            }
            row[x] = static_cast<uchar>(n > 0 ? sum / n : 0);
        }
    }
    return soft;
}

} // namespace

class TestMigan : public QObject
{
    Q_OBJECT
private slots:
    void modelResources();
    void maskBoundsAndTileCount();
    void inpaintRemovesObject();
    void softMaskBinarized();
    void noHallucinatedObjectOnSoftRectMask();
    void cancelStopsWork();
    void invalidInputs();
    void repairDialogAiMode();
};

void TestMigan::modelResources()
{
    bool ok = false;
    QString error;
    const QByteArray param = AiModels::load(QStringLiteral("migan512.param"), &ok, &error);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(AiModels::sha256Hex(param),
             QStringLiteral("52731757f4c7fd468a1ba602f84db9f80adae35119e051a5045bfc0ae46c46c7"));
    const QByteArray bin = AiModels::load(QStringLiteral("migan512.bin"), &ok, &error);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(AiModels::sha256Hex(bin),
             QStringLiteral("0ffaf6b31639df0dc2e1fc82574a4c25d01d4473b74d496851b582f8ad4cfcdb"));
    QVERIFY2(MiganInpaint::instance().isAvailable(), qPrintable(MiganInpaint::instance().lastError()));
    QVERIFY(AiModels::builtinModels().contains(QStringLiteral("migan512.bin")));
}

void TestMigan::maskBoundsAndTileCount()
{
    const QImage mask = makeObjectMask(QSize(160, 120));
    QCOMPARE(MiganInpaint::maskBounds(mask), QRect(54, 38, 52, 44));
    QCOMPARE(MiganInpaint::tileCount(QSize(160, 120), QRect(54, 38, 52, 44)), 1);
    QCOMPARE(MiganInpaint::tileCount(QSize(20, 20), QRect()), 0);
    QVERIFY(MiganInpaint::tileCount(QSize(2000, 2000), QRect(0, 0, 1800, 1800)) > 1);
}

void TestMigan::inpaintRemovesObject()
{
    const QImage src = makeSceneWithObject();
    const QImage mask = makeObjectMask(src.size());
    int calls = 0;
    int totalReported = 0;
    const MiganResult res = MiganInpaint::instance().inpaint(
        src, mask, MiganOptions(), [&calls, &totalReported](int, int total) {
            totalReported = total;
            ++calls;
            return true;
        });
    QVERIFY2(res.ok, qPrintable(res.error));
    QVERIFY(!res.cancelled);
    QCOMPARE(res.image.size(), src.size());
    QCOMPARE(res.image.format(), QImage::Format_ARGB32);
    QCOMPARE(res.tiles, 1);
    QCOMPARE(totalReported, 1);
    QCOMPARE(calls, 2); // 开始(0) + 完成(1)

    // 未涂抹区域逐像素保持原值（含 alpha）
    for (int y = 0; y < src.height(); ++y) {
        for (int x = 0; x < src.width(); ++x) {
            if (mask.constScanLine(y)[x] == 0)
                QCOMPARE(res.image.pixel(x, y), src.pixel(x, y));
        }
    }
    // 涂抹的红色物体应被明显消除，接近周围浅灰背景
    const QRect inner(62, 46, 40, 28);
    const double before = redExcess(src, inner);
    const double after = redExcess(res.image, inner);
    QVERIFY2(before > 100.0, qPrintable(QString::number(before)));
    QVERIFY2(after < 35.0, qPrintable(QStringLiteral("before %1 after %2").arg(before).arg(after)));
}

void TestMigan::softMaskBinarized()
{
    // 画笔蒙版带软边：中心 200（>=128 视为涂抹），外圈 90（<128 视为保留）
    const QImage src = makeSceneWithObject();
    QImage soft(src.size(), QImage::Format_Grayscale8);
    soft.fill(0);
    for (int y = 38; y < 82; ++y)
        for (int x = 54; x < 106; ++x)
            soft.scanLine(y)[x] = 200;
    for (int y = 34; y < 86; ++y)
        for (int x = 50; x < 110; ++x)
            if (soft.constScanLine(y)[x] == 0)
                soft.scanLine(y)[x] = 90;

    const MiganResult res = MiganInpaint::instance().inpaint(src, soft);
    QVERIFY2(res.ok, qPrintable(res.error));
    const QRect inner(62, 46, 40, 28);
    const double before = redExcess(src, inner);
    const double after = redExcess(res.image, inner);
    QVERIFY2(before > 100.0, qPrintable(QString::number(before)));
    QVERIFY2(after < 35.0, qPrintable(QStringLiteral("soft mask before %1 after %2").arg(before).arg(after)));
    // 低于阈值的羽化外圈应保持原值
    QCOMPARE(res.image.pixel(51, 35), src.pixel(51, 35));
}

void TestMigan::noHallucinatedObjectOnSoftRectMask()
{
    // 回归：软边矩形蒙版送入 MI-GAN 时若未二值化，会「补出」深色的门窗物体
    const QImage src = makeSkyBalloonScene();
    const QImage soft = makeSoftRectMask(src.size());
    const MiganResult res = MiganInpaint::instance().inpaint(src, soft);
    QVERIFY2(res.ok, qPrintable(res.error));
    QCOMPARE(res.image.size(), src.size());

    // 未涂抹（含低阈值羽化带）的像素必须逐像素保持原值
    for (int y = 0; y < src.height(); ++y) {
        for (int x = 0; x < src.width(); ++x) {
            if (soft.constScanLine(y)[x] < 128)
                QCOMPARE(res.image.pixel(x, y), src.pixel(x, y));
        }
    }
    // 消除区域内不得出现深色门窗/边框：天空应是明亮浅蓝
    int dark = 0;
    double blueSum = 0.0;
    int count = 0;
    for (int y = 130; y < 270; ++y) {
        for (int x = 202; x < 278; ++x) {
            const QColor c = res.image.pixelColor(x, y);
            if (c.red() < 150 || c.green() < 170 || c.blue() < 180)
                ++dark;
            blueSum += c.blue();
            ++count;
        }
    }
    QVERIFY2(dark == 0, qPrintable(QStringLiteral("检测到 %1 个深色伪影像素（可能是门窗幻觉）").arg(dark)));
    QVERIFY2(blueSum / count > 215.0, qPrintable(QStringLiteral("平均蓝通道 %1，背景未正确重建").arg(blueSum / count)));
}

void TestMigan::cancelStopsWork()
{
    const QImage src = makeSceneWithObject();
    const QImage mask = makeObjectMask(src.size());
    int calls = 0;
    const MiganResult res = MiganInpaint::instance().inpaint(
        src, mask, MiganOptions(), [&calls](int /*done*/, int /*total*/) {
            ++calls;
            return false;
        });
    QVERIFY(res.cancelled);
    QVERIFY(!res.ok);
    QVERIFY(res.image.isNull());
    QCOMPARE(calls, 1);
}

void TestMigan::invalidInputs()
{
    const QImage src = makeSceneWithObject();
    const QImage mask = makeObjectMask(src.size());
    MiganResult res = MiganInpaint::instance().inpaint(QImage(), mask);
    QVERIFY(!res.ok);
    QVERIFY2(res.error.contains(QStringLiteral("图片为空")), qPrintable(res.error));

    res = MiganInpaint::instance().inpaint(src, QImage(10, 10, QImage::Format_Grayscale8));
    QVERIFY(!res.ok);
    QVERIFY2(res.error.contains(QStringLiteral("蒙版尺寸")), qPrintable(res.error));

    QImage emptyMask(src.size(), QImage::Format_Grayscale8);
    emptyMask.fill(0);
    res = MiganInpaint::instance().inpaint(src, emptyMask);
    QVERIFY(!res.ok);
    QVERIFY2(res.error.contains(QStringLiteral("涂抹")), qPrintable(res.error));

    MiganOptions limit;
    limit.maxTiles = 1;
    QImage bigMask(1600, 1200, QImage::Format_Grayscale8);
    bigMask.fill(255);
    res = MiganInpaint::instance().inpaint(QImage(1600, 1200, QImage::Format_ARGB32), bigMask, limit);
    QVERIFY(!res.ok);
    QVERIFY2(res.error.contains(QStringLiteral("过大")), qPrintable(res.error));
}

void TestMigan::repairDialogAiMode()
{
    const QImage src = makeSceneWithObject();
    RepairDialog dlg(src);
    auto *mode = dlg.findChild<QComboBox *>(QStringLiteral("repairMode"));
    QVERIFY(mode);
    const int aiIndex = mode->findData(static_cast<int>(LocalEdit::RepairMode::AiInpaint));
    QVERIFY(aiIndex >= 0);
    mode->setCurrentIndex(aiIndex);
    QVERIFY(dlg.isAiMode());
    QCOMPARE(dlg.mode(), LocalEdit::RepairMode::AiInpaint);

    RepairView *view = dlg.view();
    QVERIFY(view);
    view->setBrushSize(48);
    view->paintBrushAt(QPointF(0.5, 0.5));
    QVERIFY(view->hasMaskContent());

    int calls = 0;
    const QImage out = dlg.applyTo(src, [&calls](int, int) { ++calls; return true; });
    QVERIFY2(dlg.aiError().isEmpty(), qPrintable(dlg.aiError()));
    QVERIFY(calls >= 2);
    QCOMPARE(out.size(), src.size());
    QVERIFY(out != src);
    QCOMPARE(out.pixel(2, 2), src.pixel(2, 2));

    // 取消时不修改图像，也不报错
    const QImage cancelled = dlg.applyTo(src, [](int, int) { return false; });
    QCOMPARE(cancelled, src);
    QVERIFY(dlg.aiError().isEmpty());
}

QObject *g_tMigan = new TestMigan();
#include "test_migan.moc"
