/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 全功能单元测试统一入口：逐个执行所有测试类，任一失败即返回非零。
 */
#include <QApplication>
#include <QtTest/QtTest>
#include "core/filterpipeline.h"

extern QObject *g_tUndo;
extern QObject *g_tFilter;
extern QObject *g_tLocalEdit;
extern QObject *g_tLocalDialogs;
extern QObject *g_tAnnotation;
extern QObject *g_tAnnotationUi;
extern QObject *g_tDocAligner;
extern QObject *g_tSuperRes;
extern QObject *g_tMigan;
extern QObject *g_tShortcuts;
extern QObject *g_tCropGeom;
extern QObject *g_tImageIO;
extern QObject *g_tCanvasCrop;
extern QObject *g_tInspectorDialogs;
extern QObject *g_tMainWindow;

#define RUN_SUITE(obj) do { \
    qInfo() << "=== RUN" << #obj << "==="; \
    if (QTest::qExec(obj, argc, argv) != 0) ++failed; \
} while (0)

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("simple-image-filter-tests"));
    qRegisterMetaType<FilterSpec>("FilterSpec");
    int failed = 0;
    RUN_SUITE(g_tUndo);
    RUN_SUITE(g_tFilter);
    RUN_SUITE(g_tLocalEdit);
    RUN_SUITE(g_tLocalDialogs);
    RUN_SUITE(g_tAnnotation);
    RUN_SUITE(g_tAnnotationUi);
    RUN_SUITE(g_tDocAligner);
    RUN_SUITE(g_tSuperRes);
    RUN_SUITE(g_tMigan);
    RUN_SUITE(g_tShortcuts);
    RUN_SUITE(g_tCropGeom);
    RUN_SUITE(g_tImageIO);
    RUN_SUITE(g_tCanvasCrop);
    RUN_SUITE(g_tInspectorDialogs);
    RUN_SUITE(g_tMainWindow);
    if (failed) {
        qCritical() << "FAILED SUITES:" << failed;
        return 1;
    }
    qInfo() << "ALL SUITES PASSED";
    return 0;
}
