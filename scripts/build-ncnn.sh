#!/usr/bin/env bash
# 构建 ncnn 静态库到 <repo>/build-ncnn（供 qmake 工程通过 third_party/ncnn.pri 链接）。
# 用法：bash scripts/build-ncnn.sh [build-dir]
# 说明：
#   - Linux/macOS 默认使用 NCNN_OPENMP=OFF + NCNN_SIMPLEOMP=ON，生成不依赖 libgomp 的静态库，
#     便于 AppImage / RPM（CentOS 7）分发；
#   - Windows(MinGW) 默认使用 NCNN_OPENMP=ON（复用项目已有的 libgomp），
#     因为 simpleomp 在 MinGW 下缺少 pthread_once 实现；
#   - 可通过环境变量 CMAKE / JOBS / NCNN_OPENMP / NCNN_SIMPLEOMP 覆盖。
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD_DIR="${1:-$ROOT/build-ncnn}"
JOBS="${JOBS:-}"
if [ -z "$JOBS" ]; then
    JOBS=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
fi

CMAKE_BIN="${CMAKE:-}"
if [ -z "$CMAKE_BIN" ]; then
    if command -v cmake >/dev/null 2>&1; then
        CMAKE_BIN=cmake
    elif command -v cmake3 >/dev/null 2>&1; then
        CMAKE_BIN=cmake3
    else
        echo "cmake not found (需要 CMake >= 3.5)" >&2
        exit 1
    fi
fi

GEN="Unix Makefiles"
NCNN_OPENMP="${NCNN_OPENMP:-}"
NCNN_SIMPLEOMP="${NCNN_SIMPLEOMP:-}"
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*)
        GEN="MinGW Makefiles"
        NCNN_OPENMP="${NCNN_OPENMP:-ON}"
        NCNN_SIMPLEOMP="${NCNN_SIMPLEOMP:-OFF}"
        ;;
    *)
        NCNN_OPENMP="${NCNN_OPENMP:-OFF}"
        NCNN_SIMPLEOMP="${NCNN_SIMPLEOMP:-ON}"
        ;;
esac

echo "ncnn: cmake=$CMAKE_BIN generator=$GEN openmp=$NCNN_OPENMP simpleomp=$NCNN_SIMPLEOMP -> $BUILD_DIR"
"$CMAKE_BIN" -S "$ROOT/third_party/ncnn" -B "$BUILD_DIR" -G "$GEN" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DNCNN_VULKAN=OFF \
    -DNCNN_OPENMP="$NCNN_OPENMP" \
    -DNCNN_SIMPLEOMP="$NCNN_SIMPLEOMP" \
    -DNCNN_BUILD_TOOLS=OFF \
    -DNCNN_BUILD_EXAMPLES=OFF \
    -DNCNN_BUILD_BENCHMARK=OFF \
    -DNCNN_BUILD_TESTS=OFF \
    -DNCNN_PYTHON=OFF \
    -DNCNN_SHARED_LIB=OFF
"$CMAKE_BIN" --build "$BUILD_DIR" --target ncnn -j "$JOBS"
echo "ncnn static library ready: $BUILD_DIR/src/libncnn.a"
