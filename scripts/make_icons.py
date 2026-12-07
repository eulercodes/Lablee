#!/usr/bin/env python3
"""Generate every app icon size from the master logo PNG.

Usage: python3 scripts/make_icons.py path/to/e_logo.png
Outputs: resources/icons/app/lablee-<N>.png, packaging/windows/lablee.ico,
         packaging/macos/lablee.icns
"""
import sys
from pathlib import Path
from PIL import Image

SIZES = [16, 24, 32, 48, 64, 128, 256, 512]
root = Path(__file__).resolve().parent.parent
src = Image.open(sys.argv[1]).convert("RGBA")

# Pad to a square canvas with ~8% margin so the mark never touches the edge.
side = int(max(src.size) * 1.16)
canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
canvas.paste(src, ((side - src.width) // 2, (side - src.height) // 2), src)

out = root / "resources/icons/app"
out.mkdir(parents=True, exist_ok=True)
for s in SIZES:
    canvas.resize((s, s), Image.LANCZOS).save(out / f"lablee-{s}.png")

master = canvas.resize((1024, 1024), Image.LANCZOS)
win = root / "packaging/windows"; win.mkdir(parents=True, exist_ok=True)
master.save(win / "lablee.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
mac = root / "packaging/macos"; mac.mkdir(parents=True, exist_ok=True)
master.save(mac / "lablee.icns")
print("icons written")
