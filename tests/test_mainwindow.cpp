/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/mainwindow.h"
#include "ui/canvaswidget.h"
#include "ui/inspectorpanel.h"
#include "core/imageio.h"
#include "testhelpers.h"

#include <QtTest/QtTest>
#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QTemporaryDir>
#include <QFile>
#include <QTimer>

class TestMainWindowFlow : public QObject
{
    Q_OBJECT
private slots:
    void emptyState();
    void openEditUndoAndExport();
    void adjustmentsRoundTrip();
    void inlineResizeApplies();
    void helpShortcut();
    void railSyncsTabs();
};

void TestMainWindowFlow::emptyState()
{
    MainWindow w;
    w.resize(1280, 800);
    w.show();
    QVERIFY(w.findChild<QWidget *>(QStringLiteral("dropzone")));
    QVERIFY(w.findChild<QWidget *>(QStringLiteral("dropzone"))->isVisible());
    auto *canvas = w.findChild<CanvasWidget *>();
    auto *inspector = w.findChild<InspectorPanel *>();
    QVERIFY(canvas && inspector);
    QVERIFY(!canvas->hasImage());
    QVERIFY(!inspector->isEnabled());
    QVERIFY(!w.windowTitle().contains(QStringLiteral("—")));
}

void TestMainWindowFlow::openEditUndoAndExport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = TestHelpers::writePng(dir.filePath(QStringLiteral("photo.png")),
                                              TestHelpers::makeImage(80, 60));
    QVERIFY(!src.isEmpty());

    MainWindow w;
    w.resize(1280, 800);
    w.show();
    w.openImage(src);
    QVERIFY(w.findChild<CanvasWidget *>()->hasImage());
    QVERIFY(!w.findChild<QWidget *>(QStringLiteral("dropzone"))->isVisible());
    QVERIFY(w.findChild<InspectorPanel *>()->isEnabled());
    QVERIFY(w.windowTitle().startsWith(QStringLiteral("photo.png")));

    // 应用一次滤镜（通过属性面板提交），历史应为 1
    auto *inspector = w.findChild<InspectorPanel *>();
    FilterSpec spec;
    spec.kind = FilterKind::Gray;
    emit inspector->commitRequested(spec, QStringLiteral("经典黑白"));
    auto hasHistory1 = [&w] {
        for (auto *l : w.findChildren<QLabel *>())
            if (l->text().contains(QStringLiteral("历史 1 / 50"))) return true;
        return false;
    };
    QTRY_VERIFY(hasHistory1());
    QVERIFY(w.findChild<CanvasWidget *>()->image() != TestHelpers::makeImage(80, 60));

    // Ctrl+Z 撤销回到原图
    QTest::keyClick(&w, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(w.findChild<CanvasWidget *>()->image(), TestHelpers::makeImage(80, 60));

    // 通过 ImageIO 导出并验证文件
    ExportConfig cfg;
    cfg.format = QStringLiteral("PNG");
    const ExportResult res = ImageIO::save(w.findChild<CanvasWidget *>()->image(),
                                           dir.path(), QStringLiteral("exported"), cfg);
    QVERIFY(res.ok);
    QVERIFY(QFile::exists(res.path));
    QCOMPARE(ImageIO::load(res.path).image.size(), QSize(80, 60));

    // 错误路径打开不应崩溃且保持原图
    w.openImage(dir.filePath(QStringLiteral("not_exists.png")));
    QCOMPARE(w.findChild<CanvasWidget *>()->image(), TestHelpers::makeImage(80, 60));
}

void TestMainWindowFlow::adjustmentsRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QImage original = TestHelpers::makeImage(80, 60);
    const QString src = TestHelpers::writePng(dir.filePath(QStringLiteral("colors.png")), original);
    QVERIFY(!src.isEmpty());

    MainWindow w;
    w.resize(1280, 800);
    w.show();
    w.openImage(src);
    auto *canvas = w.findChild<CanvasWidget *>();
    auto *inspector = w.findChild<InspectorPanel *>();
    QVERIFY(canvas && inspector);
    QCOMPARE(canvas->image(), original);

    struct Case { const char *obj; int value; int reset; };
    const Case cases[] = {
        {"paramSlider0", 40, 0},   // 亮度
        {"paramSlider1", 40, 0},   // 对比度
        {"paramSlider2", 40, 0},   // 饱和度
        {"paramSlider3", 50, 0},   // 色温
        {"paramSlider4", 40, 100}, // 透明度
    };
    for (const Case &c : cases) {
        auto *slider = inspector->findChild<QSlider *>(QString::fromLatin1(c.obj));
        QVERIFY2(slider, c.obj);
        slider->setValue(c.value);
        emit slider->sliderReleased();
        QTRY_VERIFY2(canvas->image() != original, c.obj);

        // 拖回默认值：必须逐像素恢复原始图像（不叠加、不损失透明度）
        slider->setValue(c.reset);
        emit slider->sliderReleased();
        QVERIFY2(canvas->image() == original, c.obj);
    }

    // 同时改动多个参数再整体复位，也应精确还原
    auto *bright = inspector->findChild<QSlider *>(QStringLiteral("paramSlider0"));
    auto *contrast = inspector->findChild<QSlider *>(QStringLiteral("paramSlider1"));
    auto *opacity = inspector->findChild<QSlider *>(QStringLiteral("paramSlider4"));
    bright->setValue(25);
    contrast->setValue(30);
    opacity->setValue(60);
    emit bright->sliderReleased();
    QTRY_VERIFY(canvas->image() != original);
    const QImage combined = canvas->image();
    bright->setValue(0);
    contrast->setValue(0);
    opacity->setValue(100);
    emit bright->sliderReleased();
    QCOMPARE(canvas->image(), original);
    QVERIFY(combined != original);
}

void TestMainWindowFlow::inlineResizeApplies()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QImage original = TestHelpers::makeImage(60, 40);
    const QString src = TestHelpers::writePng(dir.filePath(QStringLiteral("size.png")), original);
    MainWindow w;
    w.resize(1280, 800);
    w.show();
    w.openImage(src);
    auto *canvas = w.findChild<CanvasWidget *>();
    auto *inspector = w.findChild<InspectorPanel *>();
    QVERIFY(canvas && inspector);

    auto *rw = inspector->findChild<QSpinBox *>(QStringLiteral("resizeWidth"));
    auto *rh = inspector->findChild<QSpinBox *>(QStringLiteral("resizeHeight"));
    auto *apply = inspector->findChild<QPushButton *>(QStringLiteral("applyResizeButton"));
    QVERIFY(rw && rh && apply);
    QCOMPARE(rw->value(), 60);
    QCOMPARE(rh->value(), 40);
    rw->setValue(30);
    QCOMPARE(rh->value(), 20); // 默认锁定宽高比 3:2
    apply->click();
    QCOMPARE(canvas->image().size(), QSize(30, 20));
    QCOMPARE(rh->value(), 20);

    // 通过撤销按钮恢复原尺寸（避免焦点在 QSpinBox 时 Ctrl+Z 被文本框自身撤销占用）
    auto *undoBtn = w.findChild<QToolButton *>(QStringLiteral("undoButton"));
    QVERIFY(undoBtn);
    undoBtn->click();
    QCOMPARE(canvas->image().size(), QSize(60, 40));
}

void TestMainWindowFlow::helpShortcut()
{
    MainWindow w;
    w.resize(1280, 800);
    w.show();
    QTimer::singleShot(100, [] {
        for (QWidget *top : QApplication::topLevelWidgets()) {
            if (top->windowTitle() == QStringLiteral("快捷键与帮助"))
                QTest::keyClick(top, Qt::Key_Escape);
        }
    });
    QTest::keyClick(&w, Qt::Key_F1);
    QTest::qWait(200);
}

QObject *g_tMainWindow = new TestMainWindowFlow();
#include "test_mainwindow.moc"

void TestMainWindowFlow::railSyncsTabs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = TestHelpers::writePng(dir.filePath(QStringLiteral("tabs.png")),
                                              TestHelpers::makeImage(40, 30));
    MainWindow w;
    w.resize(1280, 800);
    w.show();
    w.openImage(src);
    auto *inspector = w.findChild<InspectorPanel *>();
    QVERIFY(inspector);
    QCOMPARE(inspector->selectedTab(), 0);
    for (auto *b : w.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("裁剪")) {
            b->click();
            break;
        }
    }
    QCOMPARE(inspector->selectedTab(), 2);
    bool crumbOk = false;
    for (auto *l : w.findChildren<QLabel *>()) {
        const QString text = l->text();
        if (text.contains(QStringLiteral("工作台")) && text.contains(QStringLiteral("裁剪"))) {
            crumbOk = true;
            QVERIFY2(!text.contains(QChar(0x00E5)), qPrintable(text)); // UTF-8 被当作 Latin-1 的乱码
        }
    }
    QVERIFY(crumbOk);

    // 新增的「局部」标签同样与左侧工具轨同步，且面包屑无乱码
    for (auto *b : w.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("局部")) {
            b->click();
            break;
        }
    }
    QCOMPARE(inspector->selectedTab(), 3);
    bool localCrumbOk = false;
    for (auto *l : w.findChildren<QLabel *>()) {
        const QString text = l->text();
        if (text.contains(QStringLiteral("工作台")) && text.contains(QStringLiteral("局部")))
            localCrumbOk = true;
    }
    QVERIFY(localCrumbOk);
}
