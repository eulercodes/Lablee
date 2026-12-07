#!/usr/bin/env python3
"""Tiny stand-in teacher used by the tests and as a template for your own scripts.

Contract: read --image, write predictions to --out (or stdout when --out is omitted).
Lablee JSON: {"objects": [{"class": str, "type": "box|obb|polygon|cuboid", "points": [[x, y], ...], "score": float}]}
Box points are two opposite corners in image pixels.
"""
import argparse
import json
import sys

ap = argparse.ArgumentParser()
ap.add_argument("--image", required=True)
ap.add_argument("--out")
ap.add_argument("--conf", type=float, default=0.25)
ap.add_argument("--format", default="lablee", choices=["lablee", "yolo"])
ap.add_argument("--fail", action="store_true")
args = ap.parse_args()
if args.fail:
    print("simulated model crash", file=sys.stderr)
    sys.exit(3)

objs = [
    {"class": "cat", "type": "box", "points": [[10, 20], [110, 90]], "score": 0.91},
    {"class": "dog", "type": "polygon", "points": [[200, 50], [260, 60], [240, 120]], "score": 0.80},
    {"class": "noise", "type": "box", "points": [[1, 1], [5, 5]], "score": 0.05},
]
objs = [o for o in objs if o["score"] >= args.conf]

if args.format == "yolo":
    text = "0 0.2 0.3 0.1 0.2\n"
else:
    text = json.dumps({"objects": objs})
if args.out:
    with open(args.out, "w") as f:
        f.write(text)
else:
    sys.stdout.write(text)
