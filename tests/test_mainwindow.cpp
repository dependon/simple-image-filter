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
    for (auto *l : w.findChildren<QLabel *>())
        if (l->text().contains(QStringLiteral("裁剪"))) crumbOk = true;
    QVERIFY(crumbOk);
}
