#-------------------------------------------------
#
# Project created by QtCreator 2020-12-14T15:11:40
#
#-------------------------------------------------

QT       += core gui concurrent

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = simple-image-filter
TEMPLATE = app
CONFIG -= app_bundle
CONFIG += c++17 link_pkgconfig

# 版本号：可在命令行以 VERSION=x.y.z 覆盖（CI / 打包脚本使用）
isEmpty(VERSION): VERSION = 2.1.0
DEFINES += APP_VERSION=\\\"$$VERSION\\\"

# OpenMP 默认启用；CentOS 7 等旧工具链下可用 CONFIG+=no_openmp 关闭
!contains(CONFIG, no_openmp) {
    QMAKE_CXXFLAGS += -fopenmp
    LIBS += -fopenmp
}

# 使用新版 gcc 但需要兼容旧版 libstdc++ 发行版时启用（如 CentOS 7）
contains(CONFIG, static_libstdcpp) {
    QMAKE_CXXFLAGS += -D_GLIBCXX_USE_CXX11_ABI=0
    QMAKE_LFLAGS += -static-libstdc++
    QMAKE_LFLAGS += -static-libgcc
}

# Qt 5.9 的 qmake 尚不认识 c++17，可显式追加标准参数
contains(CONFIG, force_cxx17) {
    QMAKE_CXXFLAGS += -std=c++17
}

# 默认无 DTK：仅在显式传入 CONFIG+=use_dtk 且系统提供 dtkwidget 时启用
contains(CONFIG, use_dtk) {
    qtHaveModule(dtkwidget) {
        PKGCONFIG += dtkwidget
        DEFINES += USE_DTK
    }
}

DEFINES += QT_DEPRECATED_WARNINGS

win32: RC_ICONS = icon/simple-image-filter.ico

INCLUDEPATH += \
    api \
    core \
    ui \
    view \
    control

SOURCES += \
    main.cpp \
    application.cpp \
    api/imageapi.cpp \
    core/undocontroller.cpp \
    core/filterpipeline.cpp \
    core/filterlibrary.cpp \
    core/localedit.cpp \
    core/annotation.cpp \
    core/aimodels.cpp \
    core/docaligner.cpp \
    core/superres.cpp \
    core/migan.cpp \
    core/cropgeometry.cpp \
    core/imageio.cpp \
    ui/theme.cpp \
    ui/icons.cpp \
    ui/canvaswidget.cpp \
    ui/inspectorpanel.cpp \
    ui/dialogs.cpp \
    ui/cropview.cpp \
    ui/localviews.cpp \
    ui/localdialogs.cpp \
    ui/annotationview.cpp \
    ui/annotationpanel.cpp \
    ui/mainwindow.cpp \

HEADERS += \
    application.h \
    api/imageapi.h \
    core/shortcuts.h \
    core/undocontroller.h \
    core/filterpipeline.h \
    core/filterlibrary.h \
    core/localedit.h \
    core/annotation.h \
    core/aimodels.h \
    core/docaligner.h \
    core/superres.h \
    core/migan.h \
    core/cropgeometry.h \
    core/imageio.h \
    ui/theme.h \
    ui/icons.h \
    ui/canvaswidget.h \
    ui/inspectorpanel.h \
    ui/dialogs.h \
    ui/cropview.h \
    ui/localviews.h \
    ui/localdialogs.h \
    ui/annotationview.h \
    ui/annotationpanel.h \
    ui/mainwindow.h \

# 在 qmake 阶段生成 .qm（所有平台），满足安装与便携包需要
LRELEASE_BIN = $$shell_path($$[QT_INSTALL_BINS]/lrelease)
win32: LRELEASE_BIN = $$LRELEASE_BIN.exe
!exists($$LRELEASE_BIN) {
    LRELEASE_BIN = lrelease
}
TS_FILES = $$files($$PWD/translations/*.ts)
for(tsfile, TS_FILES) {
    qmfile = $$replace(tsfile, \\.ts$, .qm)
    system($$LRELEASE_BIN $$tsfile -qm $$qmfile)
}

unix {
isEmpty(PREFIX): PREFIX = /usr
}

APPSHAREDIR = $${PREFIX}/share/simple-image-filter
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = $${PREFIX}/bin

translations.path = $$APPSHAREDIR/translations
translations.files = $$PWD/translations/*.qm

desktop.path = $${PREFIX}/share/applications/
desktop.files = $$PWD/install/simple-image-filter.desktop

icon.path = $${PREFIX}/share/icons/hicolor/256x256/apps
icon.files = $$PWD/icon/256x256/simple-image-filter.png

!isEmpty(target.path): INSTALLS += target translations icon desktop

RESOURCES += qrc.qrc

# 轻量推理运行时 ncnn（静态库，预先由 scripts/build-ncnn.sh 构建到 build-ncnn/）
include(../third_party/ncnn.pri)

TRANSLATIONS += \
    translations/simple-image-filter_en.ts \
    translations/simple-image-filter_zh_CN.ts \
    translations/simple-image-filter_zh_TW.ts \
    translations/simple-image-filter_zh_HK.ts \
    translations/simple-image-filter_es.ts \
    translations/simple-image-filter_pl.ts \
    translations/simple-image-filter_ja.ts \
    translations/simple-image-filter_de.ts \
    translations/simple-image-filter_ko.ts \
    translations/simple-image-filter_it.ts \
    translations/simple-image-filter_fr.ts \
    translations/simple-image-filter_ru.ts \
    translations/simple-image-filter_pt.ts \
    translations/simple-image-filter_pt_BR.ts \
    translations/simple-image-filter_fi.ts \
    translations/simple-image-filter_vi.ts \
    translations/simple-image-filter_tr.ts \
    translations/simple-image-filter_th.ts \
    translations/simple-image-filter_hu.ts \
    translations/simple-image-filter_ro.ts \
    translations/simple-image-filter_nl.ts \
    translations/simple-image-filter_et.ts \
    translations/simple-image-filter_bg.ts \
    translations/simple-image-filter_cs.ts \
    translations/simple-image-filter_da.ts \
    translations/simple-image-filter_el.ts
