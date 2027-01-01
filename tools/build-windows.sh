#!/usr/bin/env bash
# 交叉编译 Windows 版（x86_64）。
#
# 依赖 tools/setup-win-env.sh 解包出来的 Fedora MinGW 工具链与 Qt6：
#   ~/.cache/bili-qt-win/root/usr/x86_64-w64-mingw32/sys-root/mingw
# 产物：build-win/bili-qt.exe，以及可直接拷到 Windows 运行的运行库与插件。
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WIN="${BILI_QT_WIN:-$HOME/.cache/bili-qt-win}"
SYSROOT="$WIN/root/usr/x86_64-w64-mingw32/sys-root/mingw"
CXX="$WIN/root/usr/bin/x86_64-w64-mingw32-g++"
LINUX_MOC="$HOME/.cache/bili-qt-dev/root/usr/lib64/qt6/libexec/moc"
OUT="$ROOT/build-win"
OBJ="$WIN/obj"
MOCDIR="$WIN/moc"

[ -x "$CXX" ] || { echo "缺少 MinGW 工具链，先运行 tools/setup-win-env.sh" >&2; exit 1; }
[ -x "$LINUX_MOC" ] || { echo "缺少 moc（Linux Qt 6.12.1），先运行 tools/setup-build-env.sh" >&2; exit 1; }

mkdir -p "$OUT" "$OBJ" "$MOCDIR"

QTINC="$SYSROOT/include/qt6"
INCS="-I$QTINC -I$QTINC/QtCore -I$QTINC/QtGui -I$QTINC/QtWidgets -I$QTINC/QtNetwork -I$QTINC/QtMultimedia -I$ROOT/src -I$ROOT/third_party"
DEFS="-DQT_NO_DEBUG -DUNICODE -D_UNICODE -DWIN32 -D_WINDOWS -DQT_CORE_LIB -DQT_GUI_LIB -DQT_WIDGETS_LIB -DQT_NETWORK_LIB -DQT_MULTIMEDIA_LIB"
CFLAGS="-std=c++17 -O2 -Wall -Wextra $DEFS $INCS"

# moc 用 Linux 上同版本的 Qt 6.12.1，生成的代码是平台无关的
for header in "$ROOT"/src/*.h; do
  grep -q 'Q_OBJECT' "$header" || continue
  name="$(basename "${header%.h}")"
  moc="$MOCDIR/moc_$name.cpp"
  if [ -f "$moc" ] && [ "$moc" -nt "$header" ]; then continue; fi
  echo "MOC $name"
  "$LINUX_MOC" $INCS "$header" -o "$moc"
done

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
  "$CXX" $CFLAGS -c "$src" -o "$obj"
done

echo "LINK $OUT/bili-qt.exe"
"$CXX" -o "$OUT/bili-qt.exe" "${objects[@]}" \
  -L"$SYSROOT/lib" -mwindows \
  -lQt6Widgets -lQt6Gui -lQt6Multimedia -lQt6Network -lQt6Core

# 部署运行库、Qt DLL 与插件
python3 "$ROOT/tools/deploy-win.py" "$OUT" "$SYSROOT"
ls -lh "$OUT/bili-qt.exe"
