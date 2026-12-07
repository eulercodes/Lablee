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
macdeployqt "$ROOT/dist/Lablee.app"

# Build the DMG ourselves instead of using "macdeployqt -dmg": on GitHub's macOS runners hdiutil sporadically fails
# with "Resource busy" (a race with XProtect scanning the new image, actions/runner-images#7522). Sync, then retry.
STAGE="$ROOT/dist/dmg-stage"
DMG="$ROOT/dist/Lablee-$VERSION-macos.dmg"
rm -rf "$STAGE" "$DMG"
mkdir -p "$STAGE"
cp -R "$ROOT/dist/Lablee.app" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
# Detach leftovers from a previous attempt, if any.
for vol in /Volumes/Lablee*; do
  if [ -d "$vol" ]; then hdiutil detach "$vol" -force >/dev/null 2>&1 || true; fi
done
ok=0
for attempt in 1 2 3 4 5 6; do
  sync
  if hdiutil create -volname "Lablee" -srcfolder "$STAGE" -fs HFS+ -format UDZO -ov "$DMG"; then ok=1; break; fi
  echo "hdiutil failed (attempt $attempt of 6), retrying..." >&2
  rm -f "$DMG"
  sleep $((attempt * 5))
done
rm -rf "$STAGE"
[ "$ok" = 1 ] || { echo "Could not create the DMG" >&2; exit 1; }
echo "Built: $DMG (unsigned; sign and notarize before distributing)"
