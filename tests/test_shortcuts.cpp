/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/shortcuts.h"

#include <QtTest/QtTest>

class TestShortcuts : public QObject
{
    Q_OBJECT
private slots:
    void allEntriesParseable();
    void requiredShortcutsPresent();
};

void TestShortcuts::allEntriesParseable()
{
    const auto entries = Shortcuts::all();
    QVERIFY(entries.size() >= 10);
    for (const auto &e : entries) {
        QVERIFY2(!e.group.isEmpty(), qPrintable(e.name));
        QVERIFY2(!e.name.isEmpty(), qPrintable(e.key));
        QVERIFY2(!QKeySequence(e.key).isEmpty(), qPrintable(e.key));
    }
}

void TestShortcuts::requiredShortcutsPresent()
{
    QString joined;
    for (const auto &e : Shortcuts::all())
        joined += e.key + QStringLiteral("|");
    for (const char *k : {Shortcuts::Open, Shortcuts::Paste, Shortcuts::Undo,
                          Shortcuts::Redo, Shortcuts::RedoAlt, Shortcuts::Reset,
                          Shortcuts::Export, Shortcuts::ZoomIn, Shortcuts::ZoomOut,
                          Shortcuts::FitWindow, Shortcuts::ActualSize,
                          Shortcuts::RotateLeft, Shortcuts::RotateRight,
                          Shortcuts::Compare, Shortcuts::Help, Shortcuts::Quit}) {
        QVERIFY2(joined.contains(QString::fromLatin1(k)), k);
    }
    // 关键一致性：帮助与实际绑定同源
    QCOMPARE(QString::fromLatin1(Shortcuts::ZoomIn), QStringLiteral("Ctrl+="));
    QCOMPARE(QString::fromLatin1(Shortcuts::Reset), QStringLiteral("Ctrl+E"));
    QCOMPARE(QString::fromLatin1(Shortcuts::Export), QStringLiteral("Ctrl+S"));
}

QObject *g_tShortcuts = new TestShortcuts();
#include "test_shortcuts.moc"
