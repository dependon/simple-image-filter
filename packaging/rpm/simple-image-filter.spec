%{!?_version:%global _version 2.0.0}

Name:           simple-image-filter
Version:        %{_version}
Release:        1.el7
Summary:        Simple image processing tool
License:        GPLv3+
URL:            https://gitee.com/liuminghang/simple-image-filter
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  qt5-qtbase-devel
BuildRequires:  qt5-linguist
Requires:       qt5-qtbase
Requires:       qt5-qtbase-gui
Requires:       hicolor-icon-theme

%description
A lightweight Qt image editor with filters, basic adjustments, crop,
resizing and export to PNG/JPG/WebP.

%prep
%setup -q

%build
# 若存在 devtoolset 则启用（CentOS 7 系统 gcc 4.8 不支持 C++17）。
# 同时静态链接 libstdc++/libgcc，使二进制在未安装 SCL 的普通 CentOS 7 上也能运行。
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

# 构建 ncnn 静态库（CentOS 7 无 OpenMP，用 simpleomp，避免引入 libgomp）
bash scripts/build-ncnn.sh

QMAKE=/usr/lib64/qt5/bin/qmake
if [ ! -x "$QMAKE" ]; then
    QMAKE=$(command -v qmake-qt5 || true)
fi
if [ -z "$QMAKE" ]; then
    echo "qmake-qt5 not found, install qt5-qtbase-devel" >&2
    exit 1
fi

"$QMAKE" simple-image-filter-process.pro \
    VERSION="%{version}" \
    PREFIX=/usr \
    CONFIG+=release \
    CONFIG+=no_openmp \
    CONFIG+=static_libstdcpp \
    CONFIG+=force_cxx17
make %{?_smp_mflags}

%install
rm -rf %{buildroot}
make install INSTALL_ROOT=%{buildroot}
install -Dm644 debian/simple-image-filter.1 %{buildroot}%{_mandir}/man1/simple-image-filter.1

%files
%{_bindir}/simple-image-filter
%{_datadir}/applications/simple-image-filter.desktop
%{_datadir}/icons/hicolor/256x256/apps/simple-image-filter.png
%{_datadir}/simple-image-filter/translations/*.qm
%{_mandir}/man1/simple-image-filter.1*

%changelog
* Thu Dec 31 2026 liuminghang <liuminghang0821@gmail.com> - %{version}-1
- Release %{version}
