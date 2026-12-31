# ncnn 静态库（由 CMake 预先构建到仓库根目录 build-ncnn/，见 scripts/build-ncnn.*）
NCNN_ROOT = $$PWD/ncnn
NCNN_BUILD = $$PWD/../build-ncnn
INCLUDEPATH += $$NCNN_BUILD/src $$NCNN_ROOT/src
LIBS += -L$$NCNN_BUILD/src -lncnn
win32 {
    LIBS += -lws2_32
}
unix {
    LIBS += -lpthread -ldl
}
