#!/usr/bin/env bash
# 用 tools/setup-build-env.sh 解包出的工具链编译并链接 bili-qt。
# 不依赖系统安装 cmake / qt6-devel。
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEV="${BILI_QT_DEV:-$HOME/.cache/bili-qt-dev}"
QTINC="$DEV/root/usr/include/qt6"
GXX="$DEV/root/usr/bin/g++"
MOC="$DEV/root/usr/lib64/qt6/libexec/moc"
OUT="$ROOT/build"
OBJ="$DEV/build/obj"
MOCDIR="$DEV/build/moc"

[ -x "$GXX" ] || { echo "缺少工具链，先运行 tools/setup-build-env.sh" >&2; exit 1; }

export COMPILER_PATH="$DEV/root/usr/libexec/gcc/x86_64-redhat-linux/16"
export CPLUS_INCLUDE_PATH="$DEV/root/usr/include/c++/16:$DEV/root/usr/include/c++/16/x86_64-redhat-linux"
export LIBRARY_PATH="$DEV/lib:$DEV/root/usr/lib64:$DEV/root/usr/lib/gcc/x86_64-redhat-linux/16"

INCS="-I$QTINC -I$QTINC/QtCore -I$QTINC/QtGui -I$QTINC/QtWidgets -I$QTINC/QtNetwork -I$QTINC/QtMultimedia -I$ROOT/src -I$ROOT/third_party"
DEFS="-DQT_NO_DEBUG -DQT_CORE_LIB -DQT_GUI_LIB -DQT_WIDGETS_LIB -DQT_NETWORK_LIB -DQT_MULTIMEDIA_LIB"
CFLAGS="-std=c++17 -fno-use-linker-plugin -fPIC -O2 -Wall -Wextra $DEFS $INCS"

mkdir -p "$OUT" "$OBJ" "$MOCDIR"

# 只对含 Q_OBJECT 的头文件跑 moc，且头文件没变就跳过
for header in "$ROOT"/src/*.h; do
  grep -q 'Q_OBJECT' "$header" || continue
  name="$(basename "${header%.h}")"
  moc="$MOCDIR/moc_$name.cpp"
  if [ -f "$moc" ] && [ "$moc" -nt "$header" ]; then
    continue
  fi
  echo "MOC $name"
  "$MOC" $INCS "$header" -o "$moc"
done

shopt -s nullglob
sources=("$ROOT"/src/*.cpp "$ROOT"/third_party/qrcodegen.cpp "$MOCDIR"/*.cpp)
objects=()
for src in "${sources[@]}"; do
  base="$(basename "${src%.cpp}")"
  obj="$OBJ/$base.o"
  objects+=("$obj")
  needs_build=0
  if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ "$ROOT/CMakeLists.txt" -nt "$obj" ]; then
    needs_build=1
  else
    # 头文件也可能改变类的成员/布局（例如 MainWindow），只用源文件时间判断会漏掉
    for header in "$ROOT"/src/*.h "$ROOT"/third_party/*.hpp; do
      if [ "$header" -nt "$obj" ]; then
        needs_build=1
        break
      fi
    done
  fi
  if [ "$needs_build" -eq 0 ]; then
    continue
  fi
  echo "CC $base"
  "$GXX" $CFLAGS -c "$src" -o "$obj"
done

echo "LINK $OUT/bili-qt"
"$GXX" -fno-use-linker-plugin "${objects[@]}" -L"$DEV/lib" \
  -lQt6Widgets -lQt6Gui -lQt6Multimedia -lQt6Network -lQt6Core -o "$OUT/bili-qt"
ls -lh "$OUT/bili-qt"
