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
    void strengthBlending();
    void adjustmentsChangePixels();
    void asyncLatestOnly();
    void cancelPendingDiscardsResult();
};

void TestFilterPipeline::allNamesUnique()
{
    const FilterKind kinds[] = {
        FilterKind::None, FilterKind::Warm, FilterKind::Cool, FilterKind::OldPhoto,
        FilterKind::Gray, FilterKind::Bilateral, FilterKind::Metal, FilterKind::Inverse,
        FilterKind::Laplace, FilterKind::Sobel, FilterKind::Contour, FilterKind::Binary,
        FilterKind::Adjust
    };
    std::set<QString> names;
    for (auto k : kinds) {
        const QString n = FilterPipeline::filterName(k);
        QVERIFY(!n.isEmpty());
        names.insert(n);
    }
    QCOMPARE(static_cast<int>(names.size()), 13);
}

void TestFilterPipeline::everyPresetProducesValidImage()
{
    const QImage base = TestHelpers::makeImage(32, 24);
    const FilterKind kinds[] = {
        FilterKind::None, FilterKind::Warm, FilterKind::Cool, FilterKind::OldPhoto,
        FilterKind::Gray, FilterKind::Bilateral, FilterKind::Metal, FilterKind::Inverse,
        FilterKind::Laplace, FilterKind::Sobel, FilterKind::Contour, FilterKind::Binary
    };
    for (auto k : kinds) {
        FilterSpec s;
        s.kind = k;
        const QImage out = FilterPipeline::applySync(base, s);
        QVERIFY2(!out.isNull(), qPrintable(FilterPipeline::filterName(k)));
        QCOMPARE(out.size(), base.size());
    }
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
