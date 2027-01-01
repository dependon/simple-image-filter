/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/aimodels.h"
#include "core/migan.h"
#include "ui/localdialogs.h"
#include "ui/localviews.h"

#include <QComboBox>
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

} // namespace

class TestMigan : public QObject
{
    Q_OBJECT
private slots:
    void modelResources();
    void maskBoundsAndTileCount();
    void inpaintRemovesObject();
    void softMaskBinarized();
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
