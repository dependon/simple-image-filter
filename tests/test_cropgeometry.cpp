/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/cropgeometry.h"
#include "testhelpers.h"

#include <QtTest/QtTest>

#include <cmath>

class TestCropGeometry : public QObject
{
    Q_OBJECT
private slots:
    void ratioParsing();
    void constrainBoundsAndRatio();
    void fromPointsAndCenterRatio();
    void resizeHandles();
    void hitTesting();
    void viewMapping();
    void fittedRect();
    void applyRectAndEllipse();
};

void TestCropGeometry::ratioParsing()
{
    QCOMPARE(CropGeometry::parseRatio(QStringLiteral("4:3")), 4.0 / 3.0);
    QCOMPARE(CropGeometry::parseRatio(QStringLiteral("1:1")), 1.0);
    QCOMPARE(CropGeometry::parseRatio(QStringLiteral("16:9")), 16.0 / 9.0);
    QCOMPARE(CropGeometry::parseRatio(QStringLiteral("2.5")), 2.5);
    QVERIFY(CropGeometry::parseRatio(QStringLiteral("abc")) <= 0.0);
    QVERIFY(CropGeometry::parseRatio(QStringLiteral("0:3")) <= 0.0);
    QVERIFY(CropGeometry::parseRatio(QString()) <= 0.0);
    QCOMPARE(CropGeometry::formatRatio(1.0), QStringLiteral("1:1"));
    QCOMPARE(CropGeometry::formatRatio(4.0 / 3.0), QStringLiteral("4:3"));
    QCOMPARE(CropGeometry::formatRatio(0.0), QStringLiteral("自由"));
}

void TestCropGeometry::constrainBoundsAndRatio()
{
    const QSize sz(100, 80);
    const CropRect oob = CropGeometry::constrain(CropRect{-20, -10, 200, 200}, sz, 0.0);
    QCOMPARE(oob, (CropRect{0, 0, 100, 80}));

    const CropRect small = CropGeometry::constrain(CropRect{50, 40, 2, 2}, sz, 0.0, 8);
    QVERIFY(small.width >= 8 && small.height >= 8);
    QVERIFY(small.x + small.width <= sz.width());
    QVERIFY(small.y + small.height <= sz.height());

    const CropRect locked = CropGeometry::constrain(CropRect{10, 10, 60, 40}, sz, 16.0 / 9.0);
    QVERIFY(std::abs(locked.width / static_cast<double>(locked.height) - 16.0 / 9.0) < 0.05);
    QVERIFY(locked.x + locked.width <= sz.width());
    QVERIFY(locked.y + locked.height <= sz.height());
}

void TestCropGeometry::fromPointsAndCenterRatio()
{
    const QSize sz(100, 80);
    const CropRect r = CropGeometry::fromPoints(QPoint(60, 50), QPoint(10, 10), sz);
    QCOMPARE(r, (CropRect{10, 10, 51, 41}));

    const CropRect center(20, 10, 40, 40);
    const CropRect with1 = CropGeometry::withRatio(center, 1.0, sz);
    QVERIFY(std::abs(with1.width - with1.height) <= 1);
    QVERIFY(std::abs((with1.x + with1.width / 2.0) - 40.0) <= 2.0);
    QVERIFY(std::abs((with1.y + with1.height / 2.0) - 30.0) <= 2.0);
}

void TestCropGeometry::resizeHandles()
{
    const QSize sz(100, 100);
    const CropRect base{20, 20, 40, 40};
    const CropRect left = CropGeometry::resizeHandle(base, CropGeometry::Left, QPoint(-10, 0), 0.0, sz);
    QCOMPARE(left.x, 10);
    QCOMPARE(left.width, 50);
    QCOMPARE(left.y, base.y);
    QCOMPARE(left.height, base.height);

    const CropRect br = CropGeometry::resizeHandle(base, CropGeometry::BottomRight, QPoint(10, 5), 0.0, sz);
    QCOMPARE(br.width, 50);
    QCOMPARE(br.height, 45);
    QCOMPARE(br.x, base.x);

    const CropRect tl = CropGeometry::resizeHandle(base, CropGeometry::TopLeft, QPoint(-5, -5), 1.0, sz);
    QVERIFY(std::abs(tl.width - tl.height) <= 1);
    QVERIFY(tl.x + tl.width <= sz.width());
}

void TestCropGeometry::hitTesting()
{
    const QRectF sel(10, 10, 80, 60);
    QCOMPARE(CropGeometry::hitTest(sel, QPoint(10, 10)), CropGeometry::TopLeft);
    QCOMPARE(CropGeometry::hitTest(sel, QPoint(90, 70)), CropGeometry::BottomRight);
    QCOMPARE(CropGeometry::hitTest(sel, QPoint(50, 10)), CropGeometry::Top);
    QCOMPARE(CropGeometry::hitTest(sel, QPoint(90, 40)), CropGeometry::Right);
    QCOMPARE(CropGeometry::hitTest(sel, QPoint(50, 40)), CropGeometry::NoHandle);
    QVERIFY(CropGeometry::inSelection(sel, QPoint(50, 40)));
    QVERIFY(!CropGeometry::inSelection(sel, QPoint(5, 5)));
}

void TestCropGeometry::viewMapping()
{
    const QSize img(200, 100);
    const QRectF imageRect(0, 0, 100, 50);
    const CropRect r{20, 10, 80, 40};
    const QRectF v = CropGeometry::toView(r, imageRect, img);
    QCOMPARE(v, QRectF(10, 5, 40, 20));
    const CropRect back = CropGeometry::fromView(v, imageRect, img);
    QCOMPARE(back, r);
}

void TestCropGeometry::fittedRect()
{
    const QRectF r = CropGeometry::fittedImageRect(QSize(200, 100), QSize(400, 400), 16);
    QCOMPARE(r.width(), 368.0);
    QCOMPARE(r.height(), 184.0);
    QCOMPARE(r.left(), 16.0);
    QVERIFY(r.top() > 16.0); // 居中
}

void TestCropGeometry::applyRectAndEllipse()
{
    const QImage src = TestHelpers::makeImage(60, 40);
    const CropRect r{10, 5, 40, 30};
    const QImage rect = CropGeometry::apply(src, r, CropShape::Rect);
    QCOMPARE(rect.size(), QSize(40, 30));
    QCOMPARE(rect.pixel(0, 0), src.pixel(10, 5));

    const QImage ellipse = CropGeometry::apply(src, r, CropShape::Ellipse);
    QCOMPARE(ellipse.size(), QSize(40, 30));
    QCOMPARE(qAlpha(ellipse.pixel(0, 0)), 0);
    QCOMPARE(qAlpha(ellipse.pixel(20, 15)), 255);

    QVERIFY(CropGeometry::apply(src, CropRect{90, 90, 10, 10}).isNull());
    QVERIFY(CropGeometry::apply(QImage()).isNull());
}

QObject *g_tCropGeom = new TestCropGeometry();
#include "test_cropgeometry.moc"
