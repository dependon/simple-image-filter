/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/filterpipeline.h"
#include "testhelpers.h"

#include <QtTest/QtTest>

#include <set>

class TestFilterPipeline : public QObject
{
    Q_OBJECT
private slots:
    void allNamesUnique();
    void everyPresetProducesValidImage();
    void categoriesCoverAllKinds();
    void strengthBlending();
    void presetStrengthZeroReturnsInput();
    void documentScanProducesCleanPaper();
    void opticalFilterSimulationsBehave();
    void adjustmentsChangePixels();
    void adjustmentsNeutralAndWellBehaved();
    void asyncLatestOnly();
    void cancelPendingDiscardsResult();
};

void TestFilterPipeline::allNamesUnique()
{
    std::set<QString> names;
    for (FilterKind k : FilterLibrary::kinds()) {
        const QString n = FilterPipeline::filterName(k);
        QVERIFY(!n.isEmpty());
        names.insert(n);
    }
    names.insert(FilterPipeline::filterName(FilterKind::Adjust));
    // 原图 + 全部预设 + 基础调整标签，名称必须互不重复
    QCOMPARE(static_cast<int>(names.size()), FilterLibrary::kinds().size() + 1);
    QVERIFY(FilterLibrary::kinds().size() >= 40);
}

void TestFilterPipeline::everyPresetProducesValidImage()
{
    const QImage base = TestHelpers::makeImage(32, 24);
    for (FilterKind k : FilterLibrary::kinds()) {
        FilterSpec s;
        s.kind = k;
        const QImage out = FilterPipeline::applySync(base, s);
        QVERIFY2(!out.isNull(), qPrintable(FilterPipeline::filterName(k)));
        QCOMPARE(out.size(), base.size());
        if (k != FilterKind::None)
            QVERIFY2(out != base, qPrintable(FilterPipeline::filterName(k)));
    }
}

void TestFilterPipeline::categoriesCoverAllKinds()
{
    const QList<int> cats = FilterLibrary::categories();
    QCOMPARE(cats.size(), 8);
    for (int c : cats) {
        if (c == FilterLibrary::CatAll)
            continue;
        QVERIFY(!FilterLibrary::categoryName(c).isEmpty());
        QVERIFY(!FilterLibrary::kindsForCategory(c).isEmpty());
    }
    for (FilterKind k : FilterLibrary::kinds()) {
        const int cat = FilterLibrary::categoryOf(k);
        QVERIFY2(cats.contains(cat), qPrintable(FilterLibrary::name(k)));
        QVERIFY2(FilterLibrary::kindsForCategory(cat).contains(k), qPrintable(FilterLibrary::name(k)));
        QVERIFY(FilterLibrary::kindsForCategory(FilterLibrary::CatAll).contains(k));
    }
    // 分类不重复归属：每个预设只在“全部”与自身分类中出现
    for (int c : cats) {
        if (c == FilterLibrary::CatAll)
            continue;
        for (FilterKind k : FilterLibrary::kindsForCategory(c)) {
            QVERIFY(k != FilterKind::None);
            QCOMPARE(FilterLibrary::categoryOf(k), c);
        }
    }
    QCOMPARE(FilterLibrary::kindsForCategory(FilterLibrary::CatAll).size(),
             FilterLibrary::kinds().size());
}

void TestFilterPipeline::strengthBlending()
{
    const QImage base = TestHelpers::makeImage(24, 18);
    FilterSpec s0; s0.kind = FilterKind::Gray; s0.strength = 0;
    FilterSpec s50 = s0; s50.strength = 50;
    FilterSpec s100 = s0; s100.strength = 100;
    const QImage r0 = FilterPipeline::applySync(base, s0);
    const QImage r50 = FilterPipeline::applySync(base, s50);
    const QImage r100 = FilterPipeline::applySync(base, s100);
    QCOMPARE(r0, base);
    QVERIFY(r50 != base);
    QVERIFY(r100 != r50);
    const double l0 = TestHelpers::averageLuma(base);
    const double l50 = TestHelpers::averageLuma(r50);
    const double l100 = TestHelpers::averageLuma(r100);
    QVERIFY(l50 >= std::min(l0, l100) - 1.0 && l50 <= std::max(l0, l100) + 1.0);
}

void TestFilterPipeline::presetStrengthZeroReturnsInput()
{
    const QImage base = TestHelpers::makeImage(24, 18);
    for (FilterKind k : FilterLibrary::kinds()) {
        if (k == FilterKind::None)
            continue;
        FilterSpec s;
        s.kind = k;
        s.strength = 0;
        QCOMPARE(FilterPipeline::applySync(base, s), base);
    }
}

void TestFilterPipeline::documentScanProducesCleanPaper()
{
    // 模拟“手机拍纸质文档”：纸面有明暗渐变和偏色，文字为深色线条
    QImage doc(160, 120, QImage::Format_ARGB32);
    for (int y = 0; y < 120; ++y) {
        for (int x = 0; x < 160; ++x) {
            const int bg = 175 + (x * 55) / 159 - (y * 20) / 119;
            doc.setPixelColor(x, y, QColor(bg, bg - 4, bg - 10));
        }
    }
    for (int row = 0; row < 4; ++row) {
        const int top = 22 + row * 20;
        for (int x = 18; x < 138; ++x) {
            if (((x / 3) + row) % 2 == 0) {
                for (int y = top; y < top + 8; ++y)
                    doc.setPixelColor(x, y, QColor(42, 38, 34));
            }
        }
    }

    // 增强扫描：纸面必须接近纯白、文字必须明显变深
    FilterSpec enhanced;
    enhanced.kind = FilterKind::DocScan;
    const QImage scan = FilterPipeline::applySync(doc, enhanced);
    QCOMPARE(scan.size(), doc.size());
    QVERIFY2(qGray(scan.pixel(152, 8)) > 228,
             qPrintable(QStringLiteral("paper=%1").arg(qGray(scan.pixel(152, 8)))));
    QVERIFY2(qGray(scan.pixel(18, 24)) < 90,
             qPrintable(QStringLiteral("ink=%1").arg(qGray(scan.pixel(18, 24)))));

    // 黑白扫描：接近二值化，纸面纯白、文字纯黑
    FilterSpec bw;
    bw.kind = FilterKind::DocScanBW;
    const QImage scanBw = FilterPipeline::applySync(doc, bw);
    QCOMPARE(scanBw.size(), doc.size());
    const QColor paper = scanBw.pixelColor(152, 8);
    const QColor ink = scanBw.pixelColor(18, 24);
    QVERIFY2(paper.red() > 240 && paper.green() > 240 && paper.blue() > 240,
             qPrintable(QStringLiteral("paper=%1").arg(paper.red())));
    QVERIFY2(ink.red() < 40 && ink.green() < 40 && ink.blue() < 40,
             qPrintable(QStringLiteral("ink=%1").arg(ink.red())));
    QCOMPARE(paper.red(), paper.green());
    QCOMPARE(paper.green(), paper.blue());

    // 强度 50 时结果应介于原图与完整效果之间（可调）
    FilterSpec half;
    half.kind = FilterKind::DocScan;
    half.strength = 50;
    const QImage halfScan = FilterPipeline::applySync(doc, half);
    QVERIFY(halfScan != scan);
    QVERIFY(halfScan != doc);
}

void TestFilterPipeline::opticalFilterSimulationsBehave()
{
    auto regionLuma = [](const QImage &img, const QRect &r) {
        double sum = 0.0; int n = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x) {
                sum += qGray(img.pixel(x, y));
                ++n;
            }
        return n ? sum / n : 0.0;
    };

    const QImage base = TestHelpers::makeImage(64, 48);
    const double baseLuma = TestHelpers::averageLuma(base);

    // ND 减光镜：整体压暗
    FilterSpec nd; nd.kind = FilterKind::Nd;
    const QImage ndImg = FilterPipeline::applySync(base, nd);
    QVERIFY(TestHelpers::averageLuma(ndImg) < baseLuma - 20.0);

    // GND 渐变灰：顶部明显压暗，底部保持原样
    FilterSpec gnd; gnd.kind = FilterKind::Gnd;
    const QImage gndImg = FilterPipeline::applySync(base, gnd);
    const QRect topR(0, 0, 64, 4), bottomR(0, 44, 64, 4);
    QVERIFY(regionLuma(gndImg, topR) < regionLuma(base, topR) - 15.0);
    QVERIFY(std::abs(regionLuma(gndImg, bottomR) - regionLuma(base, bottomR)) < 2.0);

    // CPL 偏振镜：蓝色区域（天空）比红色区域（暖色主体）压暗更多
    QImage skyAndWall(64, 32, QImage::Format_ARGB32);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 64; ++x)
            skyAndWall.setPixelColor(x, y, x < 32 ? QColor(70, 120, 210) : QColor(200, 90, 70));
    FilterSpec cpl; cpl.kind = FilterKind::Cpl;
    const QImage cplImg = FilterPipeline::applySync(skyAndWall, cpl);
    const QRect leftR(2, 2, 28, 28), rightR(34, 2, 28, 28);
    const double dBlue = regionLuma(skyAndWall, leftR) - regionLuma(cplImg, leftR);
    const double dRed = regionLuma(skyAndWall, rightR) - regionLuma(cplImg, rightR);
    QVERIFY2(dBlue > dRed + 5.0,
             qPrintable(QStringLiteral("dBlue=%1 dRed=%2").arg(dBlue).arg(dRed)));

    // 黑柔：高光周围出现光晕，暗部被轻微提亮
    QImage spot(64, 64, QImage::Format_ARGB32);
    spot.fill(QColor(8, 8, 8));
    for (int y = 27; y < 37; ++y)
        for (int x = 27; x < 37; ++x)
            spot.setPixelColor(x, y, QColor(255, 250, 240));
    FilterSpec mist; mist.kind = FilterKind::BlackMist;
    const QImage mistImg = FilterPipeline::applySync(spot, mist);
    QVERIFY(regionLuma(mistImg, QRect(12, 27, 10, 10)) > regionLuma(spot, QRect(12, 27, 10, 10)) + 5.0);

    // 星光镜：亮点的水平方向出现星芒
    QImage starSrc(96, 96, QImage::Format_ARGB32);
    starSrc.fill(QColor(0, 0, 0));
    for (int y = 46; y < 50; ++y)
        for (int x = 46; x < 50; ++x)
            starSrc.setPixelColor(x, y, QColor(255, 255, 255));
    FilterSpec star; star.kind = FilterKind::Star;
    const QImage starImg = FilterPipeline::applySync(starSrc, star);
    int maxRay = 0;
    for (int x = 52; x < 86; ++x)
        maxRay = std::max(maxRay, qGray(starImg.pixel(x, 48)));
    QVERIFY2(maxRay > 30, qPrintable(QStringLiteral("maxRay=%1").arg(maxRay)));

    // 微距浅景深：中心保持清晰，四角明显虚化（细节方差下降）
    QImage stripes(48, 48, QImage::Format_ARGB32);
    for (int y = 0; y < 48; ++y)
        for (int x = 0; x < 48; ++x)
            stripes.setPixelColor(x, y, ((x + y) / 2) % 2 ? QColor(230, 230, 230) : QColor(20, 20, 20));
    auto stdDev = [&stripes](const QImage &img, const QRect &r) {
        double sum = 0.0, sq = 0.0; int n = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x) {
                const double v = qGray(img.pixel(x, y));
                sum += v; sq += v * v; ++n;
            }
        const double mean = sum / n;
        return std::sqrt(std::max(0.0, sq / n - mean * mean));
    };
    FilterSpec macro; macro.kind = FilterKind::Macro;
    const QImage macroImg = FilterPipeline::applySync(stripes, macro);
    const QRect corner(1, 1, 9, 9), center(19, 19, 9, 9);
    QVERIFY2(stdDev(macroImg, corner) < stdDev(stripes, corner) * 0.7,
             qPrintable(QStringLiteral("corner %1 -> %2").arg(stdDev(stripes, corner)).arg(stdDev(macroImg, corner))));
    QVERIFY2(stdDev(macroImg, center) > stdDev(stripes, center) * 0.8, "中心应保持清晰");
}

void TestFilterPipeline::adjustmentsChangePixels()
{
    const QImage base = TestHelpers::makeImage(32, 24);
    const double l0 = TestHelpers::averageLuma(base);
    const double a0 = TestHelpers::averageAlpha(base);

    FilterSpec bright; bright.brightness = 40;
    QVERIFY(TestHelpers::averageLuma(FilterPipeline::applySync(base, bright)) > l0 + 10);

    FilterSpec dark; dark.brightness = -40;
    QVERIFY(TestHelpers::averageLuma(FilterPipeline::applySync(base, dark)) < l0 - 10);

    FilterSpec alpha; alpha.opacity = 50;
    QVERIFY(std::abs(TestHelpers::averageAlpha(FilterPipeline::applySync(base, alpha)) - a0 * 0.5) < 3.0);

    FilterSpec warm; warm.temperature = 60;
    QVERIFY(FilterPipeline::applySync(base, warm) != base);

    FilterSpec sat; sat.saturation = 50;
    QVERIFY(FilterPipeline::applySync(base, sat) != base);

    FilterSpec contrast; contrast.contrast = 50;
    QVERIFY(FilterPipeline::applySync(base, contrast) != base);
}

void TestFilterPipeline::adjustmentsNeutralAndWellBehaved()
{
    const QImage base = TestHelpers::makeImage(32, 24);
    FilterSpec neutral;
    QVERIFY(FilterPipeline::isNeutral(neutral));
    QCOMPARE(FilterPipeline::applySync(base, neutral), base);

    // 任一参数变化都不再是中性；复位后必须逐像素等于原图
    FilterSpec s;
    s.brightness = 35;
    QVERIFY(!FilterPipeline::isNeutral(s));
    QVERIFY(FilterPipeline::applySync(base, s) != base);
    QCOMPARE(FilterPipeline::applySync(base, FilterSpec()), base);

    s = FilterSpec(); s.opacity = 99;
    QVERIFY(!FilterPipeline::isNeutral(s));
    s = FilterSpec(); s.kind = FilterKind::Warm;
    QVERIFY(!FilterPipeline::isNeutral(s));

    // 饱和度 -100：三通道相等（中性灰）
    FilterSpec gray; gray.saturation = -100;
    const QImage grayImg = FilterPipeline::applySync(base, gray);
    for (int y = 0; y < grayImg.height(); y += 5)
        for (int x = 0; x < grayImg.width(); x += 5) {
            const QRgb p = grayImg.pixel(x, y);
            QCOMPARE(qRed(p), qGreen(p));
            QCOMPARE(qGreen(p), qBlue(p));
        }

    // 色温：暖调提升红/蓝差，冷调降低
    auto redBlueDiff = [](const QImage &img) {
        double sum = 0; int n = 0;
        for (int y = 0; y < img.height(); y += 4)
            for (int x = 0; x < img.width(); x += 4) {
                sum += qRed(img.pixel(x, y)) - qBlue(img.pixel(x, y));
                ++n;
            }
        return sum / std::max(1, n);
    };
    const double diff0 = redBlueDiff(base);
    FilterSpec warm; warm.temperature = 60;
    FilterSpec cool; cool.temperature = -60;
    QVERIFY(redBlueDiff(FilterPipeline::applySync(base, warm)) > diff0 + 8.0);
    QVERIFY(redBlueDiff(FilterPipeline::applySync(base, cool)) < diff0 - 8.0);
    // 色温调节不显著改变整体亮度（白平衡增益归一化）
    const double luma0 = TestHelpers::averageLuma(base);
    QVERIFY(std::abs(TestHelpers::averageLuma(FilterPipeline::applySync(base, warm)) - luma0) < 25.0);

    // 对比度：增大时各像素偏离中灰的平均程度增大
    auto lumaDeviation = [](const QImage &img) {
        double sum = 0.0; int n = 0;
        for (int y = 0; y < img.height(); y += 3)
            for (int x = 0; x < img.width(); x += 3) {
                sum += std::abs(qGray(img.pixel(x, y)) - 127.5);
                ++n;
            }
        return n ? sum / n : 0.0;
    };
    FilterSpec moreContrast; moreContrast.contrast = 50;
    QVERIFY(lumaDeviation(FilterPipeline::applySync(base, moreContrast)) > lumaDeviation(base) + 3.0);
}

void TestFilterPipeline::asyncLatestOnly()
{
    auto *pipe = FilterPipeline::instance();
    const QImage base = TestHelpers::makeImage(24, 18);
    QSignalSpy spy(pipe, &FilterPipeline::resultReady);
    FilterSpec s1; s1.kind = FilterKind::Warm;
    FilterSpec s2; s2.kind = FilterKind::Gray;
    FilterSpec s3; s3.kind = FilterKind::Inverse;
    const int id3 = pipe->request(base, s1);
    pipe->request(base, s2);
    const int last = pipe->request(base, s3);
    QVERIFY(last > id3);

    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toInt(), last);
    QCOMPARE(spy.first().at(1).value<QImage>(), FilterPipeline::applySync(base, s3));
}

void TestFilterPipeline::cancelPendingDiscardsResult()
{
    auto *pipe = FilterPipeline::instance();
    const QImage base = TestHelpers::makeImage(48, 36);
    QSignalSpy spy(pipe, &FilterPipeline::resultReady);
    FilterSpec s; s.kind = FilterKind::Bilateral;
    pipe->request(base, s);
    pipe->cancelPending();
    QTest::qWait(300);
    QCOMPARE(spy.count(), 0);
}

QObject *g_tFilter = new TestFilterPipeline();
#include "test_filterpipeline.moc"
