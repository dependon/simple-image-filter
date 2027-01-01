#!/usr/bin/env bash
# 将 build-appdir.sh 生成的 AppDir 打包为 .AppImage。
# 可在无 FUSE 的普通 CI 主机上运行（自动解包 appimagetool）。
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION="${VERSION:-2.1.0}"
OUT="${OUT:-$ROOT/dist}"
APPDIR="${APPDIR:-$OUT/AppDir}"
TOOLS="${APPIMAGE_TOOLS:-$OUT/appimage-tools}"
APPIMAGETOOL="$TOOLS/appimagetool"

if [ ! -d "$APPDIR" ]; then
    echo "AppDir not found: $APPDIR (run build-appdir.sh first)" >&2
    exit 1
fi
mkdir -p "$TOOLS"
if [ ! -x "$APPIMAGETOOL" ]; then
    echo "Downloading appimagetool..."
    curl -fsSL --retry 4 --retry-delay 2 -o "$APPIMAGETOOL" \
        "https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
    chmod +x "$APPIMAGETOOL"
fi
if [ ! -d "$TOOLS/squashfs-root" ]; then
    (cd "$TOOLS" && "$APPIMAGETOOL" --appimage-extract >/dev/null)
fi

TARGET="$OUT/simple-image-filter-${VERSION}-x86_64.AppImage"
ARCH=x86_64 VERSION="$VERSION" \
    "$TOOLS/squashfs-root/AppRun" --no-appstream "$APPDIR" "$TARGET"
echo "AppImage: $TARGET"
