#!/usr/bin/env bash
# Build a Lablee AppImage. Run on Linux (x86_64 or aarch64) with Qt 6.4+ dev packages installed.
# Build on the OLDEST distro you want to support: an AppImage runs on anything with a newer glibc.
#
#   scripts/build-appimage.sh            # output: dist/Lablee-<version>-<arch>.AppImage
#   QMAKE=/path/to/qmake6 scripts/build-appimage.sh   # use a specific Qt (e.g. from aqtinstall)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build-appimage"
APPDIR="$BUILD/AppDir"
TOOLS="$BUILD/tools"
export ARCH="${ARCH:-$(uname -m)}"
VERSION="$(sed -n 's/^project(Lablee VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"

export QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake || true)}"
[ -n "$QMAKE" ] || { echo "qmake6 not found; set QMAKE=/path/to/qmake6" >&2; exit 1; }
# Lets the tools run on CI machines and containers without FUSE.
export APPIMAGE_EXTRACT_AND_RUN=1

rm -rf "$APPDIR"
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/usr -DLABLEE_BUILD_TESTS=OFF \
      ${CMAKE_PREFIX_PATH:+-DCMAKE_PREFIX_PATH="$CMAKE_PREFIX_PATH"}
cmake --build "$BUILD"
DESTDIR="$APPDIR" cmake --install "$BUILD"

mkdir -p "$TOOLS" "$ROOT/dist"
fetch() { [ -x "$TOOLS/$1" ] || { curl -fsSL -o "$TOOLS/$1" "$2"; chmod +x "$TOOLS/$1"; }; }
LD_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous"
fetch "linuxdeploy-$ARCH.AppImage"            "$LD_URL/linuxdeploy-$ARCH.AppImage"
fetch "linuxdeploy-plugin-qt-$ARCH.AppImage"  "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage"

# The plugin must be discoverable next to linuxdeploy under its expected name.
ln -sf "$TOOLS/linuxdeploy-plugin-qt-$ARCH.AppImage" "$TOOLS/linuxdeploy-plugin-qt.AppImage" 2>/dev/null || true
export PATH="$TOOLS:$PATH"

# Bundle the Wayland platform plugins when the Qt install has them (apt: qt6-wayland).
PLUGDIR="$("$QMAKE" -query QT_INSTALL_PLUGINS)/platforms"
EXTRA=""
for p in libqwayland-generic.so libqwayland-egl.so; do
  [ -f "$PLUGDIR/$p" ] && EXTRA="${EXTRA:+$EXTRA;}$p"
done
if [ -n "$EXTRA" ]; then
  export EXTRA_PLATFORM_PLUGINS="$EXTRA"
else
  echo "WARNING: Qt Wayland plugins not found (apt: qt6-wayland). The AppImage will fail on Wayland-only sessions." >&2
fi
export LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
export OUTPUT="$ROOT/dist/Lablee-$VERSION-$ARCH.AppImage"

cd "$BUILD"
LD="$TOOLS/linuxdeploy-$ARCH.AppImage"
"$LD" --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/lablee" \
    --desktop-file "$APPDIR/usr/share/applications/io.lablee.Lablee.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/io.lablee.Lablee.png" \
    --plugin qt

# linuxdeploy-plugin-qt does not copy every Wayland plugin group; add the ones Qt looks for at run time.
QTPLUG="$("$QMAKE" -query QT_INSTALL_PLUGINS)"
for d in wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
  if [ -d "$QTPLUG/$d" ] && [ ! -d "$APPDIR/usr/plugins/$d" ]; then cp -r "$QTPLUG/$d" "$APPDIR/usr/plugins/$d"; fi
done

"$LD" --appdir "$APPDIR" --output appimage

echo "Built: $OUTPUT"
