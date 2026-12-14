#!/usr/bin/env bash
# Smoke test for a built Lablee binary or AppImage. It needs no display.
#   scripts/smoke-test.sh build/lablee
#   APPIMAGE_EXTRACT_AND_RUN=1 scripts/smoke-test.sh dist/Lablee-0.1.23-x86_64.AppImage
#   scripts/smoke-test.sh dist/Lablee-0.1.23-win64/lablee.exe      (Git Bash on Windows)
# Checks: the binary starts, reports its version, accepts a clean project (exit 0) and rejects a broken one (exit 1).
# Exit codes are checked first; output text is checked only when the platform delivers it.
set -u
[ $# -ge 1 ] || { echo "usage: $0 <lablee binary> [args...]" >&2; exit 2; }
LABLEE=("$@")
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1 (expected $3, got $2)"; fail=1; fi; }

for d in ok bad; do
  mkdir -p "$dir/$d/labels/yolo"
  # 2x2 PPM: Qt reads it without any image plugin, so this works in every package
  printf 'P3\n2 2\n255\n255 0 0 0 255 0\n0 0 255 255 255 255\n' > "$dir/$d/a.ppm"
  echo thing > "$dir/$d/labels/classes.txt"
done
echo "0 0.5 0.5 0.5 0.5" > "$dir/ok/labels/yolo/a.txt"
echo "9 0.5 0.5 0.5 0.5" > "$dir/bad/labels/yolo/a.txt"   # class id 9 with one class defined

out="$("${LABLEE[@]}" --version 2>&1)"; rc=$?
check "--version exits 0" "$rc" 0
if [ -n "$out" ]; then case "$out" in Lablee*) echo "ok    version text: $out";; *) echo "FAIL  unexpected version text: $out"; fail=1;; esac
else echo "note  --version printed nothing (a GUI-subsystem binary without a console)"; fi

"${LABLEE[@]}" --validate "$dir/ok" >/dev/null 2>&1; check "--validate on a clean project exits 0" "$?" 0
out="$("${LABLEE[@]}" --validate "$dir/bad" 2>&1)"; rc=$?
check "--validate on a broken project exits 1" "$rc" 1
if [ -n "$out" ]; then case "$out" in *class-invalid*) echo "ok    reports class-invalid";; *) echo "FAIL  report text lacks class-invalid: $out"; fail=1;; esac; fi

[ "$fail" = 0 ] && echo "smoke test passed" || echo "smoke test FAILED"
exit "$fail"
