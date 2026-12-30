/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/undocontroller.h"
#include "testhelpers.h"

#include <QtTest/QtTest>

class TestUndoController : public QObject
{
    Q_OBJECT
private slots:
    void initState();
    void pushUndoRedo();
    void identicalImageIgnored();
    void stepLimit();
    void clearResets();
};

void TestUndoController::initState()
{
    UndoController u(10);
    const QImage img = TestHelpers::makeImage(16, 12);
    QSignalSpy imgSpy(&u, &UndoController::imageChanged);
    QSignalSpy stateSpy(&u, &UndoController::stateChanged);
    u.setInitial(img);
    QCOMPARE(u.canUndo(), false);
    QCOMPARE(u.canRedo(), false);
    QCOMPARE(u.count(), 0);
    QCOMPARE(u.maxSteps(), 10);
    QCOMPARE(u.initialImage(), img);
    QCOMPARE(imgSpy.count(), 1);
    QCOMPARE(stateSpy.count(), 1);
}

void TestUndoController::pushUndoRedo()
{
    UndoController u;
    const QImage a = TestHelpers::makeImage(16, 12);
    QImage b = a.copy();
    b.fill(Qt::blue);
    u.setInitial(a);

    QSignalSpy imgSpy(&u, &UndoController::imageChanged);
    u.push(a, b, QStringLiteral("调色"));
    QCOMPARE(u.canUndo(), true);
    QCOMPARE(u.canRedo(), false);
    QCOMPARE(u.count(), 1);
    QCOMPARE(imgSpy.count(), 1);
    QCOMPARE(imgSpy.last().at(0).value<QImage>(), b);

    u.undo();
    QCOMPARE(u.canUndo(), false);
    QCOMPARE(u.canRedo(), true);
    QCOMPARE(u.count(), 0);
    QCOMPARE(imgSpy.last().at(0).value<QImage>(), a);

    u.redo();
    QCOMPARE(u.canUndo(), true);
    QCOMPARE(u.canRedo(), false);
    QCOMPARE(u.count(), 1);
    QCOMPARE(imgSpy.last().at(0).value<QImage>(), b);
}

void TestUndoController::identicalImageIgnored()
{
    UndoController u;
    const QImage a = TestHelpers::makeImage(8, 8);
    u.setInitial(a);
    u.push(a, a, QStringLiteral("无变化"));
    QCOMPARE(u.count(), 0);
    QCOMPARE(u.canUndo(), false);
}

void TestUndoController::stepLimit()
{
    UndoController u(5);
    QImage prev = TestHelpers::makeImage(8, 8);
    u.setInitial(prev);
    for (int i = 1; i <= 8; ++i) {
        QImage next = prev.copy();
        next.fill(QColor(i * 20, 0, 0));
        u.push(prev, next, QString::number(i));
        prev = next;
    }
    QCOMPARE(u.count(), 5);
    for (int i = 0; i < 5; ++i) u.undo();
    QCOMPARE(u.canUndo(), false);
    QCOMPARE(u.canRedo(), true);
}

void TestUndoController::clearResets()
{
    UndoController u;
    const QImage a = TestHelpers::makeImage(8, 8);
    QImage b = a.copy();
    b.fill(Qt::red);
    u.setInitial(a);
    u.push(a, b, QStringLiteral("改色"));
    u.clear();
    QCOMPARE(u.canUndo(), false);
    QCOMPARE(u.canRedo(), false);
    QCOMPARE(u.count(), 0);
}

QObject *g_tUndo = new TestUndoController();
#include "test_undocontroller.moc"
