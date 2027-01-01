/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/aimodels.h"
#include "core/superres.h"
#include "ui/inspectorpanel.h"

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include <cmath>

namespace {

QImage makePattern(int w, int h)
{
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            // 左半红色渐变、右半蓝色渐变，中间硬边界；中间偏上放一块白色方块
            QColor c;
            if (x < w / 2)
                c = QColor(150 + 80 * x / std::max(1, w / 2), 40 + 30 * y / std::max(1, h), 45);
            else
                c = QColor(35, 60 + 40 * y / std::max(1, h), 160 + 70 * (x - w / 2) / std::max(1, w / 2));
            img.setPixelColor(x, y, c);
        }
    }
    for (int y = h / 3; y < h * 2 / 3; ++y)
        for (int x = w / 3; x < w * 2 / 3; ++x)
            img.setPixelColor(x, y, QColor(235, 235, 230));
    return img;
}

double regionMean(const QImage &img, int x0, int y0, int x1, int y1, int channel)
{
    double sum = 0.0;
    int n = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const QColor c = img.pixelColor(x, y);
            sum += channel == 0 ? c.red() : channel == 1 ? c.green() : c.blue();
            ++n;
        }
    }
    return n > 0 ? sum / n : 0.0;
}

double luma(const QColor &c)
{
    return 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue();
}

// 垂直硬边界附近的最大亮度梯度（衡量锐度）
double edgeSharpness(const QImage &img, int xFrom, int xTo, int y0, int y1)
{
    double best = 0.0;
    for (int y = y0; y < y1; ++y) {
        for (int x = xFrom; x < xTo - 1; ++x) {
            best = std::max(best, std::abs(luma(img.pixelColor(x + 1, y)) - luma(img.pixelColor(x, y))));
        }
    }
    return best;
}

} // namespace

class TestSuperRes : public QObject
{
    Q_OBJECT
private slots:
    void modelResources();
    void outputSizeAndLimits();
    void upscale4xPreservesContent();
    void upscale2xKeepsAlpha();
    void tiledMatchesSingleTile();
    void cancelStopsWork();
    void invalidInputs();
    void inspectorAiControls();
};

void TestSuperRes::modelResources()
{
    bool ok = false;
    QString error;
    const QByteArray param = AiModels::load(QStringLiteral("realesr_general_x4v3.param"), &ok, &error);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(AiModels::sha256Hex(param),
             QStringLiteral("8fa34c4adff27e9a7a8136ba89ba1c93d2a0b806048d2a17667da581c06994f8"));
    const QByteArray bin = AiModels::load(QStringLiteral("realesr_general_x4v3.bin"), &ok, &error);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(AiModels::sha256Hex(bin),
             QStringLiteral("bfdfaebf0b26be9442faa30b8cec617fe04a808ae2aa3616ece85b92d81ae0ce"));
    QVERIFY2(SuperRes::instance().isAvailable(), qPrintable(SuperRes::instance().lastError()));
}

void TestSuperRes::outputSizeAndLimits()
{
    QCOMPARE(SuperRes::outputSize(QSize(100, 50), 4), QSize(400, 200));
    QCOMPARE(SuperRes::outputSize(QSize(100, 50), 2), QSize(200, 100));
    QCOMPARE(SuperRes::outputSize(QSize(100, 50), 3), QSize());
    QCOMPARE(SuperRes::outputSize(QSize(), 4), QSize());

    QString error;
    QVERIFY(SuperRes::withinLimits(QSize(800, 600), 4, &error)); // 3200×2400
    QVERIFY(!SuperRes::withinLimits(QSize(4000, 3000), 4, &error));
    QVERIFY2(error.contains(QStringLiteral("上限")), qPrintable(error));
    QVERIFY(!SuperRes::withinLimits(QSize(4000, 3000), 2, &error));  // 8000×6000 = 4800 万
    QVERIFY(!SuperRes::withinLimits(QSize(7000, 600), 4, &error));   // 单边 28000
    QVERIFY(!SuperRes::withinLimits(QSize(), 4, &error));
}

void TestSuperRes::upscale4xPreservesContent()
{
    const QImage src = makePattern(48, 32);
    SuperResOptions opt;
    opt.factor = 4;
    const SuperResResult res = SuperRes::instance().upscale(src, opt);
    QVERIFY2(res.ok, qPrintable(res.error));
    QVERIFY(!res.cancelled);
    const QImage &out = res.image;
    QCOMPARE(out.size(), QSize(192, 128));
    QCOMPARE(out.format(), QImage::Format_ARGB32);

    // 左半红色、右半蓝色、中央白色方块，均值应与原图一致（允许模型轻微改动）
    const double srcLeftR = regionMean(src, 2, 2, 20, 30, 0);
    const double outLeftR = regionMean(out, 8, 8, 80, 120, 0);
    QVERIFY2(std::abs(srcLeftR - outLeftR) < 15.0,
             qPrintable(QStringLiteral("leftR %1 vs %2").arg(srcLeftR).arg(outLeftR)));
    const double srcRightB = regionMean(src, 28, 2, 46, 30, 2);
    const double outRightB = regionMean(out, 112, 8, 184, 120, 2);
    QVERIFY2(std::abs(srcRightB - outRightB) < 15.0,
             qPrintable(QStringLiteral("rightB %1 vs %2").arg(srcRightB).arg(outRightB)));
    const double outCenter = regionMean(out, 80, 52, 112, 76, 1);
    QVERIFY2(outCenter > 200.0, qPrintable(QString::number(outCenter)));

    // 确实经过模型推理：与普通双三次放大结果明显不同，且硬边界更锐利
    const QImage cubic = src.scaled(out.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32);
    double diff = 0.0;
    for (int y = 8; y < out.height() - 8; y += 3)
        for (int x = 8; x < out.width() - 8; x += 3)
            diff += std::abs(luma(out.pixelColor(x, y)) - luma(cubic.pixelColor(x, y)));
    diff /= ((out.height() - 16) / 3) * ((out.width() - 16) / 3);
    QVERIFY2(diff > 2.0, qPrintable(QString::number(diff)));

    const double aiSharp = edgeSharpness(out, 88, 104, 8, out.height() - 8);
    const double cubicSharp = edgeSharpness(cubic, 88, 104, 8, out.height() - 8);
    QVERIFY2(aiSharp >= cubicSharp,
             qPrintable(QStringLiteral("ai %1 vs cubic %2").arg(aiSharp).arg(cubicSharp)));
}

void TestSuperRes::upscale2xKeepsAlpha()
{
    QImage src(32, 24, QImage::Format_ARGB32);
    for (int y = 0; y < 24; ++y) {
        for (int x = 0; x < 32; ++x) {
            const int a = x < 12 ? 255 : (x < 20 ? 255 - (x - 12) * 31 : 0);
            src.setPixelColor(x, y, QColor(90, 160, 210, qBound(0, a, 255)));
        }
    }
    SuperResOptions opt;
    opt.factor = 2;
    const SuperResResult res = SuperRes::instance().upscale(src, opt);
    QVERIFY2(res.ok, qPrintable(res.error));
    QCOMPARE(res.image.size(), QSize(64, 48));
    QCOMPARE(res.image.format(), QImage::Format_ARGB32);

    // 完全不透明区与全透明区的 alpha 应保持，颜色也随原图
    QCOMPARE(qAlpha(res.image.pixel(4, 24)), 255);
    QCOMPARE(qAlpha(res.image.pixel(60, 24)), 0);
    QVERIFY2(std::abs(qRed(res.image.pixel(8, 24)) - 90) < 15, qPrintable(QString::number(qRed(res.image.pixel(8, 24)))));
    QVERIFY2(std::abs(qBlue(res.image.pixel(8, 24)) - 210) < 15, qPrintable(QString::number(qBlue(res.image.pixel(8, 24)))));
}

void TestSuperRes::tiledMatchesSingleTile()
{
    const QImage src = makePattern(96, 72);
    SuperResOptions single;
    single.factor = 4;
    single.tile = 512;
    single.pad = 0;
    const SuperResResult ref = SuperRes::instance().upscale(src, single);
    QVERIFY2(ref.ok, qPrintable(ref.error));
    QCOMPARE(ref.image.size(), QSize(384, 288));

    SuperResOptions tiled;
    tiled.factor = 4;
    tiled.tile = 40;
    tiled.pad = 16;
    const SuperResResult res = SuperRes::instance().upscale(src, tiled);
    QVERIFY2(res.ok, qPrintable(res.error));
    QCOMPARE(res.image.size(), ref.image.size());

    // 分块与整图结果应几乎一致（重叠上下文足以消除拼缝）
    double maxDiff = 0.0;
    double sumDiff = 0.0;
    int n = 0;
    for (int y = 0; y < res.image.height(); ++y) {
        for (int x = 0; x < res.image.width(); ++x) {
            const QColor a = res.image.pixelColor(x, y);
            const QColor b = ref.image.pixelColor(x, y);
            const double d = (std::abs(a.red() - b.red()) + std::abs(a.green() - b.green())
                              + std::abs(a.blue() - b.blue())) / 3.0;
            maxDiff = std::max(maxDiff, d);
            sumDiff += d;
            ++n;
        }
    }
    QVERIFY2(sumDiff / n < 1.0, qPrintable(QStringLiteral("mean %1 max %2").arg(sumDiff / n).arg(maxDiff)));
    QVERIFY2(maxDiff < 20.0, qPrintable(QString::number(maxDiff)));
}

void TestSuperRes::cancelStopsWork()
{
    const QImage src = makePattern(64, 64);
    SuperResOptions opt;
    opt.factor = 4;
    opt.tile = 32;
    int calls = 0;
    const SuperResResult res = SuperRes::instance().upscale(
        src, opt, [&calls](int done, int /*total*/) {
            ++calls;
            return done < 1; // 第一块完成后取消
        });
    QVERIFY(res.cancelled);
    QVERIFY(!res.ok);
    QVERIFY(res.image.isNull());
    QCOMPARE(calls, 2); // 开始(0) + 第一块完成(1)
}

void TestSuperRes::invalidInputs()
{
    SuperResResult res = SuperRes::instance().upscale(QImage());
    QVERIFY(!res.ok);
    QVERIFY(!res.error.isEmpty());

    SuperResOptions bad;
    bad.factor = 3;
    res = SuperRes::instance().upscale(makePattern(16, 16), bad);
    QVERIFY(!res.ok);
    QVERIFY2(res.error.contains(QStringLiteral("2×")) || res.error.contains(QStringLiteral("4×")),
             qPrintable(res.error));

    // 超出上限时直接拒绝，不做推理
    bad.factor = 4;
    res = SuperRes::instance().upscale(QImage(3600, 2400, QImage::Format_ARGB32), bad);
    QVERIFY(!res.ok);
    QVERIFY2(res.error.contains(QStringLiteral("上限")), qPrintable(res.error));
}

void TestSuperRes::inspectorAiControls()
{
    InspectorPanel p;
    p.setDocumentSize(QSize(800, 600));
    auto *factor = p.findChild<QComboBox *>(QStringLiteral("aiUpscaleFactor"));
    auto *info = p.findChild<QLabel *>(QStringLiteral("aiUpscaleInfo"));
    auto *button = p.findChild<QPushButton *>(QStringLiteral("aiUpscaleButton"));
    QVERIFY(factor && info && button);
    QVERIFY(button->isEnabled());
    QVERIFY2(info->text().contains(QStringLiteral("3200")) && info->text().contains(QStringLiteral("2400")),
             qPrintable(info->text()));

    QSignalSpy spy(&p, &InspectorPanel::aiUpscaleRequested);
    button->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toInt(), 4);

    factor->setCurrentIndex(1); // 2×
    QVERIFY2(info->text().contains(QStringLiteral("1600")), qPrintable(info->text()));
    button->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toInt(), 2);

    // 超大尺寸：按钮禁用并提示上限
    p.setDocumentSize(QSize(4000, 3000));
    QVERIFY(!button->isEnabled());
    QVERIFY2(info->text().contains(QStringLiteral("上限")), qPrintable(info->text()));

    // 空文档
    p.setDocumentSize(QSize());
    QVERIFY(!button->isEnabled());
    QCOMPARE(info->text(), QStringLiteral("当前 —"));
}

QObject *g_tSuperRes = new TestSuperRes();
#include "test_superres.moc"
