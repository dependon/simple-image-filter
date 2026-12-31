/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/canvaswidget.h"
#include "ui/cropview.h"
#include "ui/inspectorpanel.h"
#include "ui/dialogs.h"
#include "ui/icons.h"
#include "core/cropgeometry.h"
#include "core/shortcuts.h"
#include "testhelpers.h"

#include <QtTest/QtTest>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>

// ===================== CanvasWidget =====================
class TestCanvasAndCrop : public QObject
{
    Q_OBJECT
private slots:
    void canvasZoomAndState();
    void canvasDragDrop();
    void cropViewSelectionAndMouse();
    void cropDialogNumericControls();
};

void TestCanvasAndCrop::canvasZoomAndState()
{
    CanvasWidget c;
    c.resize(600, 400);
    c.show();
    QVERIFY(!c.hasImage());
    const QImage img = TestHelpers::makeImage(1200, 800);
    c.setImage(img);
    QVERIFY(c.hasImage());
    QCOMPARE(c.image().size(), img.size());

    c.actualSize();
    QCOMPARE(c.zoomPercent(), 100);
    c.zoomIn();
    QVERIFY(c.zoomPercent() > 100);
    c.zoomOut();
    QCOMPARE(c.zoomPercent(), 100);
    for (int i = 0; i < 60; ++i) c.zoomIn();
    QVERIFY(c.zoomPercent() <= 2000);
    for (int i = 0; i < 120; ++i) c.zoomOut();
    QVERIFY(c.zoomPercent() >= 3);
    c.fitWindow();
    QVERIFY(c.zoomPercent() > 3 && c.zoomPercent() < 100);

    c.setCheckerboard(false);
    QCOMPARE(c.checkerboard(), false);
    c.setComparing(true);
    QCOMPARE(c.comparing(), true);
}

void TestCanvasAndCrop::canvasDragDrop()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = TestHelpers::writePng(dir.filePath(QStringLiteral("drop.png")));
    CanvasWidget c;
    c.resize(400, 300);
    c.show();
    QSignalSpy spy(&c, &CanvasWidget::fileDropped);

    auto *mime = new QMimeData;
    mime->setUrls({QUrl::fromLocalFile(path)});
    QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
    c.handleDragEnter(&enter);
    QCOMPARE(spy.count(), 0); // DragEnter 绝不加载

    QDropEvent drop(QPoint(10, 10), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
    c.handleDrop(&drop);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), path);
    delete mime;

    auto *badMime = new QMimeData;
    badMime->setUrls({QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.txt")))});
    QDragEnterEvent badEnter(QPoint(10, 10), Qt::CopyAction, badMime, Qt::LeftButton, Qt::NoModifier);
    c.handleDragEnter(&badEnter);
    QVERIFY(!badEnter.isAccepted());
    delete badMime;
}

void TestCanvasAndCrop::cropViewSelectionAndMouse()
{
    CropView view;
    view.resize(640, 480);
    view.show();
    const QImage img = TestHelpers::makeImage(200, 150);
    QSignalSpy spy(&view, &CropView::selectionChanged);
    view.setImage(img);
    QVERIFY(spy.count() >= 1);
    const CropRect init = view.selection();
    QVERIFY(init.width > 0 && init.height > 0);

    view.setSelection(CropRect{20, 20, 100, 80});
    QCOMPARE(view.selection(), (CropRect{20, 20, 100, 80}));
    view.setAspectRatio(1.0);
    QVERIFY(std::abs(view.selection().width - view.selection().height) <= 1);
    view.setSelection(CropRect{9999, 9999, 500, 500});
    QVERIFY(view.selection().x + view.selection().width <= img.width());

    // 鼠标拖动选区内部，选区应移动且不越界
    const QRectF selV = view.selectionViewRect();
    const QPoint center = selV.center().toPoint();
    QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, center);
    QTest::mouseMove(&view, center + QPoint(20, 10));
    QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, center + QPoint(20, 10));
    QVERIFY(view.selection().x + view.selection().width <= img.width());
    QVERIFY(view.selection().y + view.selection().height <= img.height());

    view.setShape(CropShape::Ellipse);
    const QImage cropped = view.croppedImage();
    QCOMPARE(cropped.size(), QSize(view.selection().width, view.selection().height));
    QCOMPARE(qAlpha(cropped.pixel(0, 0)), 0);
    QCOMPARE(qAlpha(cropped.pixel(cropped.width() / 2, cropped.height() / 2)), 255);
}

void TestCanvasAndCrop::cropDialogNumericControls()
{
    const QImage img = TestHelpers::makeImage(200, 150);
    CropDialog dlg(img, 1.0, CropShape::Rect);
    auto *sx = dlg.findChild<QSpinBox *>(QStringLiteral("cropX"));
    auto *sy = dlg.findChild<QSpinBox *>(QStringLiteral("cropY"));
    auto *sw = dlg.findChild<QSpinBox *>(QStringLiteral("cropW"));
    auto *sh = dlg.findChild<QSpinBox *>(QStringLiteral("cropH"));
    QVERIFY(sx && sy && sw && sh);
    QCOMPARE(sx->value(), dlg.selection().x);
    QCOMPARE(sw->value(), dlg.selection().width);
    QVERIFY(std::abs(dlg.selection().width - dlg.selection().height) <= 1);

    sw->setValue(60);
    QVERIFY(dlg.selection().width > 0 && dlg.selection().width <= img.width());
    sx->setValue(10);
    QCOMPARE(dlg.selection().x, 10);
    const QImage out = dlg.croppedImage();
    QCOMPARE(out.size(), QSize(dlg.selection().width, dlg.selection().height));
}

// ===================== Inspector & Dialogs =====================
class TestInspectorAndDialogs : public QObject
{
    Q_OBJECT
private slots:
    void inspectorStatesAndSignals();
    void inspectorFilterCards();
    void categoryFilterShowsMatchingPresets();
    void iconsRenderFullSize();
    void inlineResizeControls();
    void exportDialogOptions();
    void helpDialogShortcuts();
};

void TestInspectorAndDialogs::inspectorStatesAndSignals()
{
    InspectorPanel p;
    auto *tabs = p.findChild<QTabWidget *>();
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 5);
    p.setEnabledEditing(false);
    for (int i = 0; i < tabs->count(); ++i) {
        QVERIFY(!tabs->isTabEnabled(i));
        QVERIFY(!tabs->widget(i)->isEnabled());
    }
    p.setEnabledEditing(true);
    for (int i = 0; i < tabs->count(); ++i) QVERIFY(tabs->isTabEnabled(i));

    QSignalSpy previewSpy(&p, &InspectorPanel::previewRequested);
    QSignalSpy commitSpy(&p, &InspectorPanel::commitRequested);
    QSignalSpy tabSpy(&p, &InspectorPanel::tabChanged);
    p.setSelectedTab(1);
    QCOMPARE(tabSpy.count(), 1);
    QCOMPARE(p.selectedTab(), 1);
    p.setSelectedTab(0);

    QSlider *bright = p.findChild<QSlider *>(QStringLiteral("paramSlider0"));
    QVERIFY(bright);
    bright->setValue(30);
    QCOMPARE(previewSpy.count(), 1);
    QCOMPARE(previewSpy.first().at(0).value<FilterSpec>().brightness, 30);
    emit bright->sliderReleased();
    QCOMPARE(commitSpy.count(), 1);

    p.resetAll();
    QCOMPARE(p.currentSpec().brightness, 0);
    QCOMPARE(p.currentSpec().opacity, 100);
    QCOMPARE(p.currentSpec().kind, FilterKind::None);
}

void TestInspectorAndDialogs::inspectorFilterCards()
{
    InspectorPanel p;
    p.resize(320, 700);
    p.show();
    p.setSelectedTab(1);
    QTest::qWait(50);
    const QImage img = TestHelpers::makeImage(64, 48);
    p.setSourceImage(img);
    const auto cards = p.findChildren<QPushButton *>(QStringLiteral("filterCard"));
    QCOMPARE(cards.size(), FilterLibrary::kinds().size());
    for (auto *card : cards) {
        auto *thumb = card->findChild<QLabel *>(QStringLiteral("thumb"));
        auto *name = card->findChild<QLabel *>(QStringLiteral("filterName"));
        QVERIFY(thumb && name);
        QCOMPARE(card->size(), QSize(88, 86));
        // 缩略图与名称不得重叠（避免卡片被样式表压缩高度）
        QVERIFY2(thumb->geometry().bottom() < name->geometry().top(),
                 qPrintable(QStringLiteral("%1: thumb %2-%3 name %4-%5")
                            .arg(card->findChild<QLabel *>(QStringLiteral("filterName"))->text())
                            .arg(thumb->geometry().top()).arg(thumb->geometry().bottom())
                            .arg(name->geometry().top()).arg(name->geometry().bottom())));
    }
    QSignalSpy previewSpy(&p, &InspectorPanel::previewRequested);
    for (auto *card : cards) {
        if (card->property("filterKind").toInt() == static_cast<int>(FilterKind::Gray)) {
            card->click();
            break;
        }
    }
    QCOMPARE(previewSpy.count(), 1);
    QCOMPARE(previewSpy.first().at(0).value<FilterSpec>().kind, FilterKind::Gray);
}

void TestInspectorAndDialogs::categoryFilterShowsMatchingPresets()
{
    InspectorPanel p;
    p.resize(320, 700);
    p.show();
    p.setSelectedTab(1);
    QTest::qWait(50);

    // 8 个分类控件：全部 / 扫描 / 人像 / 风光 / 风格 / 光学 / 特效 / 黑白
    int chipCount = 0;
    QPushButton *scanChip = nullptr;
    for (auto *b : p.findChildren<QPushButton *>()) {
        // 只统计滤镜标签页内可见的分类 chip，裁剪标签页也有同名 chip
        if (b->property("chip").toBool() && b->isVisible()) {
            ++chipCount;
            if (b->text() == QStringLiteral("扫描"))
                scanChip = b;
        }
    }
    QCOMPARE(chipCount, 8);
    QVERIFY(scanChip);

    scanChip->click();
    QTest::qWait(30);
    int visible = 0;
    bool hasDocScan = false;
    for (auto *card : p.findChildren<QPushButton *>(QStringLiteral("filterCard"))) {
        if (card->isVisible()) {
            ++visible;
            hasDocScan = hasDocScan
                || card->property("filterKind").toInt() == static_cast<int>(FilterKind::DocScan);
        }
    }
    QCOMPARE(visible, FilterLibrary::kindsForCategory(FilterLibrary::CatScan).size());
    QVERIFY(hasDocScan);

    // 切回「全部」恢复完整列表
    QPushButton *allChip = nullptr;
    for (auto *b : p.findChildren<QPushButton *>())
        if (b->property("chip").toBool() && b->isVisible() && b->text() == QStringLiteral("全部"))
            allChip = b;
    QVERIFY(allChip);
    allChip->click();
    QTest::qWait(30);
    visible = 0;
    for (auto *card : p.findChildren<QPushButton *>(QStringLiteral("filterCard")))
        if (card->isVisible()) ++visible;
    QCOMPARE(visible, FilterLibrary::kinds().size());
}

void TestInspectorAndDialogs::iconsRenderFullSize()
{
    const QStringList names = {
        QStringLiteral("undo"), QStringLiteral("redo"), QStringLiteral("compare"),
        QStringLiteral("close"), QStringLiteral("min"), QStringLiteral("max"),
        QStringLiteral("adjust"), QStringLiteral("open"), QStringLiteral("filter"),
        QStringLiteral("crop"), QStringLiteral("export"), QStringLiteral("help"),
        QStringLiteral("annotate"),
        QStringLiteral("tool_select"), QStringLiteral("tool_brush"), QStringLiteral("tool_highlight"),
        QStringLiteral("tool_eraser"), QStringLiteral("tool_line"), QStringLiteral("tool_arrow"),
        QStringLiteral("tool_rect"), QStringLiteral("tool_roundrect"), QStringLiteral("tool_ellipse"),
        QStringLiteral("tool_text")
    };
    for (const QString &name : names) {
        const QPixmap pm = ui::icon(name, Qt::white).pixmap(24, 24);
        QVERIFY2(!pm.isNull(), qPrintable(name));
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        int minX = img.width(), maxX = -1, minY = img.height(), maxY = -1, count = 0;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                if (qAlpha(img.pixel(x, y)) > 32) {
                    minX = std::min(minX, x); maxX = std::max(maxX, x);
                    minY = std::min(minY, y); maxY = std::max(maxY, y);
                    ++count;
                }
            }
        }
        QVERIFY2(count > 20, qPrintable(name));
        QVERIFY2(maxX - minX >= 9 || maxY - minY >= 9, qPrintable(name));
    }
}

void TestInspectorAndDialogs::inlineResizeControls()
{
    InspectorPanel p;
    p.setDocumentSize(QSize(200, 100));
    auto *w = p.findChild<QSpinBox *>(QStringLiteral("resizeWidth"));
    auto *h = p.findChild<QSpinBox *>(QStringLiteral("resizeHeight"));
    auto *lock = p.findChild<QPushButton *>(QStringLiteral("resizeLockRatio"));
    auto *apply = p.findChild<QPushButton *>(QStringLiteral("applyResizeButton"));
    QVERIFY(w && h && lock && apply);
    QVERIFY(lock->isChecked());
    QVERIFY(!apply->isEnabled()); // 未修改尺寸时无需应用

    QSignalSpy spy(&p, &InspectorPanel::resizeRequested);
    w->setValue(400);
    QCOMPARE(h->value(), 200);
    QVERIFY(apply->isEnabled());
    apply->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toSize(), QSize(400, 200));

    // 取消锁定后宽高独立
    lock->click();
    QVERIFY(!lock->isChecked());
    h->setValue(333);
    QCOMPARE(w->value(), 400);
    apply->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toSize(), QSize(400, 333));
}

void TestInspectorAndDialogs::exportDialogOptions()
{
    ExportDialog dlg(QStringLiteral("sample_已编辑"), true);
    auto *name = dlg.findChild<QLineEdit *>();
    auto *fmt = dlg.findChild<QComboBox *>();
    QVERIFY(name && fmt);
    QCOMPARE(name->text(), QStringLiteral("sample_已编辑"));
    QCOMPARE(fmt->count(), 3);
    fmt->setCurrentIndex(1);
    const ExportOptions o = dlg.options();
    QCOMPARE(o.format, QStringLiteral("JPG"));
    QCOMPARE(o.quality, 90);
}

void TestInspectorAndDialogs::helpDialogShortcuts()
{
    HelpDialog dlg;
    const auto labels = dlg.findChildren<QLabel *>();
    QString text;
    for (auto *l : labels) text += l->text() + QStringLiteral("|");
    for (const auto &e : Shortcuts::all())
        QVERIFY2(text.contains(e.name), qPrintable(e.name));
    QTest::keyClick(&dlg, Qt::Key_Escape);
    QCOMPARE(dlg.result(), QDialog::Rejected);
}

QObject *g_tCanvasCrop = new TestCanvasAndCrop();
QObject *g_tInspectorDialogs = new TestInspectorAndDialogs();
#include "test_ui.moc"
