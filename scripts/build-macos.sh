#!/usr/bin/env bash
# Build Lablee.app and a .dmg on macOS (Qt 6.4+ installed, e.g. from aqtinstall or the Qt installer).
#   CMAKE_PREFIX_PATH=$HOME/Qt/6.8.1/macos scripts/build-macos.sh
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build-macos"
VERSION="$(sed -n 's/^project(Lablee VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DLABLEE_BUILD_TESTS=OFF \
      ${CMAKE_PREFIX_PATH:+-DCMAKE_PREFIX_PATH="$CMAKE_PREFIX_PATH"}
cmake --build "$BUILD"
mkdir -p "$ROOT/dist"
rm -rf "$ROOT/dist/Lablee.app"
cp -R "$BUILD/lablee.app" "$ROOT/dist/Lablee.app"
macdeployqt "$ROOT/dist/Lablee.app" -dmg
mv "$ROOT/dist/Lablee.dmg" "$ROOT/dist/Lablee-$VERSION-macos.dmg"
echo "Built: $ROOT/dist/Lablee-$VERSION-macos.dmg (unsigned; sign and notarize before distributing)"
