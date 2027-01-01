/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/localdialogs.h"
#include "ui/inspectorpanel.h"
#include "core/localedit.h"
#include "testhelpers.h"

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QtTest/QtTest>

namespace {

QImage makeStripes(int w, int h)
{
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int v = ((x / 2 + y / 2) % 2 == 0) ? 235 : 25;
            img.setPixelColor(x, y, QColor(v, v, v));
        }
    return img;
}

double regionLuma(const QImage &img, const QRect &r)
{
    double sum = 0.0;
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x) {
            sum += qGray(img.pixel(x, y));
            ++n;
        }
    return n ? sum / n : 0.0;
}

} // namespace

class TestLocalDialogs : public QObject
{
    Q_OBJECT
private slots:
    void localAdjustBrushMaskAndApply();
    void localAdjustLinearRadialInvert();
    void repairDialogRemovesSpot();
    void perspectiveDialogOutputAndScan();
    void localTabButtonsEmitSignals();
};

void TestLocalDialogs::localAdjustBrushMaskAndApply()
{
    const QImage base = makeStripes(80, 60);
    LocalAdjustDialog dlg(base);
    LocalAdjustView *view = dlg.view();
    QVERIFY(view);
    QCOMPARE(view->workingSize(), base.size());
    QVERIFY(!view->hasMaskContent());
    // 没有蒙版时应用应原样返回
    QCOMPARE(dlg.applyTo(base), base);

    view->setEffect(LocalEdit::LocalEffect::Blur);
    view->setStrength(100);
    view->paintBrushAt(QPointF(0.5, 0.5));
    QVERIFY(view->hasMaskContent());
    const QImage mask = view->maskForSize(base.size());
    QCOMPARE(mask.size(), base.size());
    QVERIFY2(mask.constScanLine(30)[40] > 150, "画笔中心蒙版应接近不透明");
    QCOMPARE(mask.constScanLine(2)[2], 0);

    const QImage out = dlg.applyTo(base);
    QCOMPARE(out.size(), base.size());
    QVERIFY(out != base);
    // 角落远离画笔，必须保持原样
    QCOMPARE(out.pixel(2, 2), base.pixel(2, 2));
    // 中心被模糊，与原来的硬条纹不同
    QVERIFY2(out.pixel(40, 30) != base.pixel(40, 30), "画笔中心应被模糊修改");

    view->clearMask();
    QVERIFY(!view->hasMaskContent());
    QCOMPARE(dlg.applyTo(base), base);
}

void TestLocalDialogs::localAdjustLinearRadialInvert()
{
    // 线性/反转用均匀灰底检查亮度变化，径向/马赛克用条纹检查纹理变化
    QImage gray(100, 60, QImage::Format_ARGB32);
    gray.fill(QColor(120, 120, 120));
    const QImage base = makeStripes(100, 60);
    LocalAdjustDialog dlg(gray);
    LocalAdjustView *view = dlg.view();
    QVERIFY(view);

    // 改用“提亮”，用线性渐变蒙版：左侧 0%，右侧 100%
    auto *effect = dlg.findChild<QComboBox *>(QStringLiteral("localEffect"));
    auto *strength = dlg.findChild<QSlider *>(QStringLiteral("localStrength"));
    QVERIFY(effect && strength);
    const int upIndex = effect->findData(static_cast<int>(LocalEdit::LocalEffect::ExposureUp));
    QVERIFY(upIndex >= 0);
    effect->setCurrentIndex(upIndex);
    QCOMPARE(dlg.effect(), LocalEdit::LocalEffect::ExposureUp);
    strength->setValue(90);
    QCOMPARE(dlg.strength(), 90);

    view->setTool(LocalMaskTool::Linear);
    view->setLinearGradient(QPointF(0.35, 0.0), QPointF(0.65, 0.0));
    const QImage out = dlg.applyTo(gray);
    QCOMPARE(out.pixel(5, 30), gray.pixel(5, 30)); // 渐变起点外不变
    const double l0 = regionLuma(gray, QRect(72, 20, 20, 20));
    const double l1 = regionLuma(out, QRect(72, 20, 20, 20));
    QVERIFY2(l1 > l0 + 20.0, qPrintable(QStringLiteral("%1 -> %2").arg(l0).arg(l1)));

    // 反转蒙版：左侧生效、右侧不变
    view->setInvert(true);
    const QImage invOut = dlg.applyTo(gray);
    const double leftBefore = regionLuma(gray, QRect(4, 20, 20, 20));
    const double leftAfter = regionLuma(invOut, QRect(4, 20, 20, 20));
    QVERIFY2(leftAfter > leftBefore + 20.0, qPrintable(QStringLiteral("%1 -> %2").arg(leftBefore).arg(leftAfter)));
    QCOMPARE(invOut.pixel(95, 30), gray.pixel(95, 30));
    view->setInvert(false);

    // 径向蒙版 + 马赛克：中心变化、四角保持原样
    const int mosaicIndex = effect->findData(static_cast<int>(LocalEdit::LocalEffect::Mosaic));
    QVERIFY(mosaicIndex >= 0);
    effect->setCurrentIndex(mosaicIndex);
    strength->setValue(100);
    view->setTool(LocalMaskTool::Radial);
    view->setRadialArea(QRectF(0.3, 0.25, 0.4, 0.5));
    const QImage radOut = dlg.applyTo(base);
    QCOMPARE(radOut.pixel(2, 2), base.pixel(2, 2));
    QCOMPARE(radOut.pixel(97, 58), base.pixel(97, 58));
    QVERIFY(radOut.pixel(50, 30) != base.pixel(50, 30));
}

void TestLocalDialogs::repairDialogRemovesSpot()
{
    QImage img = makeStripes(96, 96);
    // 把中间一块改成红色物体
    for (int y = 40; y < 56; ++y)
        for (int x = 40; x < 56; ++x)
            img.setPixelColor(x, y, QColor(220, 40, 30));

    RepairDialog dlg(img);
    RepairView *view = dlg.view();
    QVERIFY(view);
    QVERIFY(!view->hasMaskContent());
    QCOMPARE(dlg.applyTo(img), img);

    view->setBrushSize(40);
    view->paintBrushAt(QPointF(0.5, 0.5));
    QVERIFY(view->hasMaskContent());
    QCOMPARE(dlg.mode(), LocalEdit::RepairMode::AiInpaint); // 默认 AI 智能消除
    auto *mode = dlg.findChild<QComboBox *>(QStringLiteral("repairMode"));
    QVERIFY(mode);
    mode->setCurrentIndex(mode->findData(static_cast<int>(LocalEdit::RepairMode::ContentAware)));
    QCOMPARE(dlg.mode(), LocalEdit::RepairMode::ContentAware);

    const QImage out = dlg.applyTo(img);
    QCOMPARE(out.size(), img.size());
    QVERIFY(out != img);
    const QColor c = out.pixelColor(48, 48);
    QVERIFY2(c.red() - c.green() < 45, qPrintable(QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue())));
    QCOMPARE(out.pixel(3, 3), img.pixel(3, 3));

    // 切换污点修复同样可以工作
    mode->setCurrentIndex(0);
    QCOMPARE(dlg.mode(), LocalEdit::RepairMode::Heal);
    const QImage healed = dlg.applyTo(img);
    QCOMPARE(healed.size(), img.size());
    QVERIFY(healed != img);
}

void TestLocalDialogs::perspectiveDialogOutputAndScan()
{
    // 用白底黑字的“文档”测试
    QImage doc(160, 120, QImage::Format_ARGB32);
    doc.fill(QColor(238, 234, 224));
    for (int row = 0; row < 4; ++row) {
        const int top = 20 + row * 22;
        for (int x = 20; x < 136; ++x)
            if (((x / 3) + row) % 2 == 0)
                for (int y = top; y < top + 9; ++y)
                    doc.setPixelColor(x, y, QColor(40, 36, 32));
    }

    PerspectiveDialog dlg(doc);
    PerspectiveView *view = dlg.view();
    QVERIFY(view);
    QCOMPARE(view->outputSize(), QSize(160, 120));
    QVERIFY(dlg.outputInfoText().contains(QStringLiteral("160 × 120")));

    view->setCorner(0, QPointF(0.1, 0.12));
    view->setCorner(1, QPointF(0.9, 0.08));
    view->setCorner(2, QPointF(0.88, 0.9));
    view->setCorner(3, QPointF(0.12, 0.86));
    const QSize expected = LocalEdit::perspectiveOutputSize(doc.size(), view->quad());
    QVERIFY(expected.width() > 90 && expected.width() < 160);
    QVERIFY(expected.height() > 70 && expected.height() < 120);
    QVERIFY(dlg.outputInfoText().contains(QStringLiteral("%1 × %2").arg(expected.width()).arg(expected.height())));

    const QImage warped = dlg.applyTo(doc);
    QCOMPARE(warped.size(), expected);
    QVERIFY(warped != doc);

    // 套用黑白扫描后输出应为灰度（三通道相等）
    auto *mode = dlg.findChild<QComboBox *>(QStringLiteral("perspectiveScanMode"));
    QVERIFY(mode);
    mode->setCurrentIndex(2);
    QCOMPARE(dlg.scanMode(), 2);
    const QImage scanned = dlg.applyTo(doc);
    QCOMPARE(scanned.size(), expected);
    for (int y = 0; y < scanned.height(); y += 7)
        for (int x = 0; x < scanned.width(); x += 7) {
            const QRgb p = scanned.pixel(x, y);
            QCOMPARE(qRed(p), qGreen(p));
            QCOMPARE(qGreen(p), qBlue(p));
        }

    // 重置四角恢复全图尺寸
    view->resetQuad();
    QCOMPARE(view->outputSize(), doc.size());
    QVERIFY(dlg.outputInfoText().contains(QStringLiteral("160 × 120")));
}

void TestLocalDialogs::localTabButtonsEmitSignals()
{
    InspectorPanel p;
    p.resize(320, 700);
    p.show();
    p.setSelectedTab(3);
    QTest::qWait(30);
    auto *localBtn = p.findChild<QPushButton *>(QStringLiteral("openLocalAdjust"));
    auto *repairBtn = p.findChild<QPushButton *>(QStringLiteral("openRepair"));
    auto *perspBtn = p.findChild<QPushButton *>(QStringLiteral("openPerspective"));
    QVERIFY(localBtn && repairBtn && perspBtn);

    QSignalSpy localSpy(&p, &InspectorPanel::localAdjustRequested);
    QSignalSpy repairSpy(&p, &InspectorPanel::repairRequested);
    QSignalSpy perspSpy(&p, &InspectorPanel::perspectiveRequested);
    localBtn->click();
    repairBtn->click();
    perspBtn->click();
    QCOMPARE(localSpy.count(), 1);
    QCOMPARE(repairSpy.count(), 1);
    QCOMPARE(perspSpy.count(), 1);
}

QObject *g_tLocalDialogs = new TestLocalDialogs();
#include "test_localdialogs.moc"
