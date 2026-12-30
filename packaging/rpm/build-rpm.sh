#!/usr/bin/env bash
# 在 CentOS 7 / manylinux2014 容器内构建 RPM 包。
# 用法：VERSION=2.0.0 bash packaging/rpm/build-rpm.sh
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION="${VERSION:-2.0.0}"
OUT="${OUT:-$ROOT/dist}"
TOPDIR="${RPM_TOPDIR:-/tmp/rpmbuild}"

mkdir -p "$OUT" "$TOPDIR"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}

# 打包干净源码树（排除开发产物）
STAGE=$(mktemp -d)
mkdir -p "$STAGE/simple-image-filter-$VERSION"
tar -C "$ROOT" \
    --exclude=./.git \
    --exclude=./dist \
    --exclude=./design \
    --exclude=./.workbuddy \
    --exclude='*.qm' \
    --exclude='*.miora' \
    -cf - . | tar -C "$STAGE/simple-image-filter-$VERSION" -xf -
tar -C "$STAGE" -czf "$TOPDIR/SOURCES/simple-image-filter-$VERSION.tar.gz" \
    "simple-image-filter-$VERSION"
rm -rf "$STAGE"

rpmbuild -ba "$ROOT/packaging/rpm/simple-image-filter.spec" \
    --define "_topdir $TOPDIR" \
    --define "_version $VERSION" \
    --define "debug_package %{nil}"

RPM=$(find "$TOPDIR/RPMS" -name "simple-image-filter-${VERSION}-*.rpm" | head -1)
if [ -z "$RPM" ]; then
    echo "RPM build produced no package" >&2
    exit 1
fi
cp -f "$RPM" "$OUT/"
echo "RPM: $OUT/$(basename "$RPM")"
