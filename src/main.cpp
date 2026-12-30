/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "application.h"
#include "ui/mainwindow.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QScreen>
#include <QStringList>
#include <QTranslator>

#ifdef USE_DTK
#include <DApplication>
DWIDGET_USE_NAMESPACE
#endif

#ifndef APP_VERSION
#define APP_VERSION "2.0.0"
#endif

namespace {

// 按优先级查找翻译目录：便携目录（Windows）/ AppImage AppDir / 系统安装路径
QStringList translationSearchPaths()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList paths;
#ifdef Q_OS_WIN
    paths << appDir + QStringLiteral("/translations");
#else
    paths << appDir + QStringLiteral("/translations")
          << appDir + QStringLiteral("/../share/simple-image-filter/translations")
          << QStringLiteral("/usr/share/simple-image-filter/translations");
#endif
    return paths;
}

void installTranslations(QCoreApplication &app)
{
    const QString localeName = QLocale::system().name();
    const QStringList paths = translationSearchPaths();
    for (const QString &path : paths) {
        QDir dir(path);
        if (!dir.exists())
            continue;
        QDirIterator it(path,
                        QStringList() << QStringLiteral("*%1.qm").arg(localeName),
                        QDir::Files);
        while (it.hasNext()) {
            it.next();
            auto *tr = new QTranslator(&app);
            if (tr->load(it.fileInfo().baseName(), it.fileInfo().absolutePath()))
                app.installTranslator(tr);
            else
                delete tr;
        }
        break;
    }
}

} // namespace

int main(int argc, char *argv[])
{
#ifdef USE_DTK
    DApplication::loadDXcbPlugin();
#endif
    Application a(argc, argv);
    a.setApplicationName(QStringLiteral("simple-image-filter"));
    a.setApplicationDisplayName(QStringLiteral("简单图像处理"));
    a.setApplicationVersion(QStringLiteral(APP_VERSION));

    installTranslations(a);

    qRegisterMetaType<isChange>("isChange");

    MainWindow w;
    if (argc > 1)
        w.openImage(QString::fromLocal8Bit(argv[1]));
    w.show();
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        w.move(avail.center() - w.rect().center());
    }
    return a.exec();
}
