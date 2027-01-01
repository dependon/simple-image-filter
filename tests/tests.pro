QT += core gui widgets testlib concurrent

CONFIG += console c++17
CONFIG -= app_bundle

TARGET = unit_tests
TEMPLATE = app

DEFINES += QT_DEPRECATED_WARNINGS

QMAKE_CXXFLAGS += -fopenmp
LIBS += -fopenmp

include(../third_party/ncnn.pri)
RESOURCES += ../src/qrc.qrc

INCLUDEPATH += \
    ../src \
    ../src/api \
    ../src/core \
    ../src/ui

SOURCES += \
    ../src/application.cpp \
    ../src/api/imageapi.cpp \
    ../src/core/undocontroller.cpp \
    ../src/core/filterpipeline.cpp \
    ../src/core/filterlibrary.cpp \
    ../src/core/localedit.cpp \
    ../src/core/annotation.cpp \
    ../src/core/aimodels.cpp \
    ../src/core/docaligner.cpp \
    ../src/core/superres.cpp \
    ../src/core/migan.cpp \
    ../src/core/cropgeometry.cpp \
    ../src/core/imageio.cpp \
    ../src/ui/theme.cpp \
    ../src/ui/icons.cpp \
    ../src/ui/canvaswidget.cpp \
    ../src/ui/inspectorpanel.cpp \
    ../src/ui/dialogs.cpp \
    ../src/ui/cropview.cpp \
    ../src/ui/localviews.cpp \
    ../src/ui/localdialogs.cpp \
    ../src/ui/annotationview.cpp \
    ../src/ui/annotationpanel.cpp \
    ../src/ui/mainwindow.cpp \
    tests.cpp \
    test_undocontroller.cpp \
    test_filterpipeline.cpp \
    test_localedit.cpp \
    test_localdialogs.cpp \
    test_annotation.cpp \
    test_annotationui.cpp \
    test_docaligner.cpp \
    test_superres.cpp \
    test_migan.cpp \
    test_shortcuts.cpp \
    test_cropgeometry.cpp \
    test_imageio.cpp \
    test_ui.cpp \
    test_mainwindow.cpp

HEADERS += \
    ../src/application.h \
    ../src/api/imageapi.h \
    ../src/core/shortcuts.h \
    ../src/core/undocontroller.h \
    ../src/core/filterpipeline.h \
    ../src/core/filterlibrary.h \
    ../src/core/localedit.h \
    ../src/core/annotation.h \
    ../src/core/aimodels.h \
    ../src/core/docaligner.h \
    ../src/core/superres.h \
    ../src/core/migan.h \
    ../src/core/cropgeometry.h \
    ../src/core/imageio.h \
    ../src/ui/theme.h \
    ../src/ui/icons.h \
    ../src/ui/canvaswidget.h \
    ../src/ui/inspectorpanel.h \
    ../src/ui/dialogs.h \
    ../src/ui/cropview.h \
    ../src/ui/localviews.h \
    ../src/ui/localdialogs.h \
    ../src/ui/annotationview.h \
    ../src/ui/annotationpanel.h \
    ../src/ui/mainwindow.h \
    testhelpers.h
