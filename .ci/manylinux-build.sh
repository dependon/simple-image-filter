#!/usr/bin/env bash
# manylinux2014（CentOS 7）容器内的通用 Linux 打包入口。
# 用法（由 .github/workflows/release.yml 的 docker run 调用）：
#   bash .ci/manylinux-build.sh appimage
#   bash .ci/manylinux-build.sh rpm
# 特性：
#   - 仅从 vault.centos.org 的 7.9.2009 仓库安装 Qt5（保持 glibc 2.17 兼容基线）
#   - 全部构建输出记录到 /workspace/.ci/build.log
#   - 任一环节失败时，通过 ::error:: 注解回传日志尾部（可在 GitHub UI/API 匿名查看），
#     并把完整日志上传 paste.rs，注解中给出链接
set -uo pipefail

MODE="${1:?usage: manylinux-build.sh appimage|rpm}"
LOG=/workspace/.ci/build.log
mkdir -p /workspace/.ci
: >"$LOG"

emit_annotations() {
    local tag="$1" n=0 line
    tail -n 8 "$LOG" | while IFS= read -r line; do
        printf '::error::[%s] %s\n' "$tag" "${line:0:980}"
    done
}

{
    echo "=== container env ==="
    uname -a
    gcc --version 2>/dev/null | head -1 || echo "gcc: MISSING"
    (command -v cmake >/dev/null && cmake --version | head -1) || echo "cmake: MISSING"
    (command -v cmake3 >/dev/null && cmake3 --version | head -1) || true
} >>"$LOG" 2>&1

printf '[sif]\nname=sif\nbaseurl=https://vault.centos.org/7.9.2009/os/x86_64/\nenabled=1\ngpgcheck=0\n[sif-updates]\nname=sif-updates\nbaseurl=https://vault.centos.org/7.9.2009/updates/x86_64/\nenabled=1\ngpgcheck=0\n[sif-extras]\nname=sif-extras\nbaseurl=https://vault.centos.org/7.9.2009/extras/x86_64/\nenabled=1\ngpgcheck=0\n' >/etc/yum.repos.d/sif.repo

PKGS="qt5-qtbase-devel qt5-linguist"
[ "$MODE" = "rpm" ] && PKGS="$PKGS rpm-build"

echo "=== yum install $PKGS ===" >>"$LOG"
if ! yum --disablerepo='*' --enablerepo=sif,sif-updates,sif-extras install -y $PKGS >>"$LOG" 2>&1; then
    emit_annotations yum
    URL=$(curl -sf --data-binary @"$LOG" https://paste.rs 2>/dev/null || true)
    [ -n "$URL" ] && echo "::error::[yum] full log: $URL"
    exit 1
fi

# cmake 兜底：镜像缺失时用容器自带 CPython 的 pip 安装
if ! command -v cmake >/dev/null 2>&1 && ! command -v cmake3 >/dev/null 2>&1; then
    PYBIN=$(ls -d /opt/python/cp3*/bin 2>/dev/null | head -1 || true)
    if [ -n "$PYBIN" ]; then
        echo "=== cmake fallback via pip ($PYBIN) ===" >>"$LOG"
        "$PYBIN/python" -m pip install -q cmake >>"$LOG" 2>&1 || true
        export PATH="$PYBIN:$PATH"
    fi
fi
if ! command -v cmake >/dev/null 2>&1 && ! command -v cmake3 >/dev/null 2>&1; then
    echo "::error::[cmake] not available in container and pip fallback failed"
    exit 1
fi

echo "=== toolchain after setup ===" >>"$LOG"
gcc --version >>"$LOG" 2>&1 | head -1
cmake --version >>"$LOG" 2>&1 | head -1 || true
/usr/lib64/qt5/bin/qmake --version >>"$LOG" 2>&1 || qmake-qt5 --version >>"$LOG" 2>&1 || true

STEP="unknown"
case "$MODE" in
    appimage)
        STEP=build-appdir
        bash packaging/appimage/build-appdir.sh >>"$LOG" 2>&1 || {
            emit_annotations "$STEP"
            URL=$(curl -sf --data-binary @"$LOG" https://paste.rs 2>/dev/null || true)
            [ -n "$URL" ] && echo "::error::[$STEP] full log: $URL"
            exit 1
        }
        ;;
    rpm)
        STEP=build-rpm
        bash packaging/rpm/build-rpm.sh >>"$LOG" 2>&1 || {
            emit_annotations "$STEP"
            URL=$(curl -sf --data-binary @"$LOG" https://paste.rs 2>/dev/null || true)
            [ -n "$URL" ] && echo "::error::[$STEP] full log: $URL"
            exit 1
        }
        ;;
    *)
        echo "unknown mode: $MODE" >&2
        exit 2
        ;;
esac

echo "=== OK ==="
tail -n 6 "$LOG"
