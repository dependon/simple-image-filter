#!/usr/bin/env bash
# 构建便携 AppDir（面向 Qt5 环境，推荐在 CentOS 7 / manylinux2014 容器内运行，
# 以产出仅依赖 glibc 2.17+ 的通用 AppImage）。
# 用法：VERSION=2.0.0 bash packaging/appimage/build-appdir.sh
# 产物：dist/AppDir（随后由 pack-appimage.sh 压成 .AppImage）
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION="${VERSION:-2.0.0}"
OUT="${OUT:-$ROOT/dist}"
APPDIR="$OUT/AppDir"
BUILD="$OUT/build-appimage"

# 1) 优先启用 devtoolset（CentOS 7 系统 gcc 4.8 不支持 C++17）
DTS_ROOT=""
for v in 11 10 9 8; do
    if [ -x "/opt/rh/devtoolset-${v}/root/usr/bin/g++" ]; then
        DTS_ROOT="/opt/rh/devtoolset-${v}/root"
        break
    fi
done
if [ -n "$DTS_ROOT" ]; then
    export PATH="$DTS_ROOT/usr/bin:$PATH"
    export LD_LIBRARY_PATH="$DTS_ROOT/usr/lib64:$DTS_ROOT/usr/lib:$DTS_ROOT/usr/lib64/dyninst:$DTS_ROOT/usr/lib/dyninst${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

QMAKE="${QMAKE:-}"
if [ -z "$QMAKE" ]; then
    for c in /usr/lib64/qt5/bin/qmake /usr/lib/x86_64-linux-gnu/qt5/bin/qmake qmake-qt5 qmake qmake6; do
        if command -v "$c" >/dev/null 2>&1; then QMAKE="$(command -v "$c")"; break; fi
    done
fi
[ -n "$QMAKE" ] || { echo "qmake not found" >&2; exit 1; }

QT_VERSION=$("$QMAKE" -query QT_VERSION)
QT_PLUGINS=$("$QMAKE" -query QT_INSTALL_PLUGINS)
echo "Using $QMAKE (Qt $QT_VERSION), plugins=$QT_PLUGINS"

EXTRA_ARGS=""
case "$QT_VERSION" in
    5.9.*|5.10.*|5.11.*)
        EXTRA_ARGS="CONFIG+=force_cxx17 CONFIG+=static_libstdcpp CONFIG+=no_openmp"
        ;;
esac

# 2) 构建 ncnn 静态库（供 qmake 链接；产物在 $ROOT/build-ncnn）
bash "$ROOT/scripts/build-ncnn.sh" "$ROOT/build-ncnn"

# 3) 编译并安装到 AppDir/usr
rm -rf "$BUILD" "$APPDIR"
mkdir -p "$BUILD"
cd "$BUILD"
# shellcheck disable=SC2086
"$QMAKE" "$ROOT/simple-image-filter-process.pro" \
    CONFIG+=release PREFIX=/usr VERSION="$VERSION" $EXTRA_ARGS
make -j"$(nproc)"
make install INSTALL_ROOT="$APPDIR"

BIN="$APPDIR/usr/bin/simple-image-filter"
LIBDIR="$APPDIR/usr/lib"
PLUGDIR="$APPDIR/usr/plugins"
mkdir -p "$LIBDIR" "$PLUGDIR/platforms" "$PLUGDIR/imageformats"

# 3) Qt 插件：xcb（X11 桌面）、offscreen/minimal（无显示环境）与图片格式插件
for p in libqxcb.so libqoffscreen.so libqminimal.so; do
    if [ -f "$QT_PLUGINS/platforms/$p" ]; then
        cp -L "$QT_PLUGINS/platforms/$p" "$PLUGDIR/platforms/"
    fi
done
# 仅复制 Qt 官方图片格式插件，避免把宿主发行版的额外插件及其私有依赖带入
for p in libqjpeg.so libqgif.so libqico.so libqwebp.so libqtiff.so libqtga.so libqwbmp.so libqicns.so; do
    if [ -f "$QT_PLUGINS/imageformats/$p" ]; then
        cp -L "$QT_PLUGINS/imageformats/$p" "$PLUGDIR/imageformats/"
    fi
done

cat > "$APPDIR/usr/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
EOF

# 4) 递归收集依赖库（排除 glibc 核心库与显卡驱动相关库，保持与宿主兼容）
is_system_lib() {
    case "$1" in
        libc.so.*|libpthread.so.*|libdl.so.*|libm.so.*|librt.so.*|libresolv.so.*|libnsl.so.*|libutil.so.*|ld-linux*) return 0 ;;
        libgcc_s.so.*|libstdc++.so.*) return 0 ;;
        libGL.so.*|libGLX.so.*|libEGL.so.*|libGLESv2.so.*|libGLdispatch.so.*|libOpenGL.so.*|libGLU.so.*) return 0 ;;
        libdrm.so.*|libgbm.so.*|libglapi.so.*|libvulkan.so.*) return 0 ;;
    esac
    return 1
}

collect_from() {
    local file="$1" line lib base
    while IFS= read -r line; do
        lib=""
        case "$line" in
            *"=> /"*) lib=$(printf '%s\n' "$line" | awk '{print $3}') ;;
            /*) lib=$(printf '%s\n' "$line" | awk '{print $1}') ;;
        esac
        [ -n "$lib" ] || continue
        base=$(basename "$lib")
        if is_system_lib "$base"; then
            continue
        fi
        if [ ! -e "$LIBDIR/$base" ]; then
            cp -L "$lib" "$LIBDIR/$base"
        fi
    done < <(ldd "$file" 2>/dev/null || true)
}

for round in 1 2 3 4 5; do
    before=$(find "$LIBDIR" -maxdepth 1 -type f | wc -l)
    collect_from "$BIN"
    for f in "$LIBDIR"/*.so*; do [ -f "$f" ] && collect_from "$f"; done
    for f in "$PLUGDIR/platforms/"*.so "$PLUGDIR/imageformats/"*.so; do
        [ -f "$f" ] && collect_from "$f"
    done
    after=$(find "$LIBDIR" -maxdepth 1 -type f | wc -l)
    [ "$before" = "$after" ] && break
done

# 5) 修正 RPATH，让可执行文件 / 库 / 插件都能在 AppDir 内解析依赖
if ! command -v patchelf >/dev/null 2>&1; then
    echo "patchelf not found, please install patchelf" >&2
    exit 1
fi
patchelf --set-rpath '$ORIGIN/../lib' "$BIN"
for f in "$LIBDIR"/*.so*; do
    [ -f "$f" ] && patchelf --set-rpath '$ORIGIN' "$f"
done
for f in "$PLUGDIR/platforms/"*.so "$PLUGDIR/imageformats/"*.so; do
    [ -f "$f" ] && patchelf --set-rpath '$ORIGIN/../../lib' "$f"
done

# 6) AppRun、桌面文件与图标
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "${0}")")"
exec "$HERE/usr/bin/simple-image-filter" "$@"
EOF
chmod +x "$APPDIR/AppRun"
cp "$ROOT/src/install/simple-image-filter.desktop" "$APPDIR/simple-image-filter.desktop"
cp "$ROOT/src/icon/256x256/simple-image-filter.png" "$APPDIR/simple-image-filter.png"

echo "AppDir ready: $APPDIR"
echo "Bundled libraries: $(find "$LIBDIR" -maxdepth 1 -type f | wc -l)"
