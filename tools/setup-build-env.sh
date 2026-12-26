#!/usr/bin/env bash
# 可复用的本地构建环境（无需 root）。
#
# 这台机器上没有安装 qt6-*-devel / cmake，所以从 Fedora 仓库解包一套
# 头文件、moc 和 g++ 到 ~/.cache/bili-qt-dev。脚本是幂等的：
# 目录已存在就直接复用，不会再下载；只有缺文件时才补下载。
#
# 用法：
#   tools/setup-build-env.sh          # 准备环境
#   tools/setup-build-env.sh build    # 准备环境并编译出 build/bili-qt
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEV="${BILI_QT_DEV:-$HOME/.cache/bili-qt-dev}"
BASE='https://dl.fedoraproject.org/pub/fedora/linux/updates/45/Everything/x86_64/Packages'
RPMS=(
  'g/gcc-c++-16.2.1-3.fc45.x86_64.rpm'
  'l/libstdc++-devel-16.2.1-3.fc45.x86_64.rpm'
  'q/qt6-qtbase-devel-6.12.1-1.fc45.x86_64.rpm'
  'q/qt6-qtmultimedia-devel-6.12.1-1.fc45.x86_64.rpm'
)

fetch() {
  local spec="$1" file="$DEV/rpms/$(basename "$1")"
  [ -s "$file" ] && return 0
  echo "下载 $(basename "$spec")"
  curl -fL --retry 5 --retry-all-errors --retry-delay 2 --max-time 600 \
    -C - -o "$file" "$BASE/$spec"
}

mkdir -p "$DEV/rpms" "$DEV/root" "$DEV/lib"
for spec in "${RPMS[@]}"; do fetch "$spec"; done

# 解包（只在 root 为空时做一次）
if [ ! -d "$DEV/root/usr/include/qt6" ]; then
  echo "解包 RPM 到 $DEV/root"
  for f in "$DEV"/rpms/*.rpm; do
    (cd "$DEV/root" && rpm2cpio "$f" | cpio -idm --quiet)
  done
fi

# g++ 依赖系统 gcc 的 include 与 libexec（只拷贝，不覆盖）
GCCDIR="/usr/lib/gcc/x86_64-redhat-linux/16"
mkdir -p "$DEV/root/usr/lib/gcc/x86_64-redhat-linux/16"
cp -a "$GCCDIR"/. "$DEV/root/usr/lib/gcc/x86_64-redhat-linux/16/"

# 链接期用到的 .so（用系统运行库）
ln -sf /usr/lib64/libstdc++.so.6 "$DEV/lib/libstdc++.so"
for lib in Core Gui Widgets Network Multimedia; do
  ln -sf "/usr/lib64/libQt6${lib}.so.6" "$DEV/lib/libQt6${lib}.so"
done

echo "构建环境就绪：$DEV"

if [ "${1:-}" = "build" ]; then
  exec "$ROOT/tools/build.sh"
fi
