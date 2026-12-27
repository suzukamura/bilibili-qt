#!/usr/bin/env bash
# 准备 Windows 交叉编译环境（无需 root）。
#
# Fedora 自带一整套 MinGW 版 Qt6 6.12.1，和本机 Linux 版 Qt 版本一致，
# 所以可以直接用 Linux 上的 moc 生成代码，再用 mingw 交叉编译器链接。
# 解包到 ~/.cache/bili-qt-win，脚本幂等，已存在就跳过下载。
set -euo pipefail

WIN="${BILI_QT_WIN:-$HOME/.cache/bili-qt-win}"
mkdir -p "$WIN/rpms" "$WIN/root"

PKGS=(
  mingw64-filesystem mingw64-binutils mingw64-crt mingw64-headers
  mingw64-gcc mingw64-gcc-c++ mingw64-libgcc mingw64-libstdc++ mingw64-winpthreads
  mingw64-qt6-qtbase-6.12.1-1.fc45 mingw64-qt6-qtmultimedia-6.12.1-1.fc45
  mingw64-qt6-qtimageformats-6.12.1-1.fc45
  mingw64-zlib mingw64-libpng mingw64-libjpeg-turbo mingw64-libwebp mingw64-win-iconv
)

if [ ! -d "$WIN/root/usr/x86_64-w64-mingw32/sys-root/mingw/include/qt6" ]; then
  echo "下载 MinGW 工具链与 Qt6（约 300MB）"
  dnf -q --setopt=cachedir="${DNF_CACHE:-/tmp/dnfcache}" download \
    --destdir="$WIN/rpms" --resolve "${PKGS[@]}"
  for f in "$WIN"/rpms/mingw64-*.rpm; do
    (cd "$WIN/root" && rpm2cpio "$f" | cpio -idm --quiet)
  done
fi

echo "Windows 交叉编译环境就绪：$WIN"
