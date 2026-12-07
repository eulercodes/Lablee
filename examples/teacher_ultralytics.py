#!/usr/bin/env python3
"""Teacher for Lablee backed by Ultralytics YOLO (detect, segment or obb weights).

Profile setup lines (run once from the Models dialog):
    {sys_python} -m venv {venv}
    {python} -m pip install ultralytics
Command:
    {python} examples/teacher_ultralytics.py --weights yolo11x.pt --image {image} --out {output} --conf {conf}
"""
import argparse
import json

from ultralytics import YOLO

ap = argparse.ArgumentParser()
ap.add_argument("--weights", required=True)
ap.add_argument("--image", required=True)
ap.add_argument("--out", required=True)
ap.add_argument("--conf", type=float, default=0.25)
args = ap.parse_args()

res = YOLO(args.weights).predict(args.image, conf=args.conf, verbose=False)[0]
names = res.names
objs = []
if getattr(res, "obb", None) is not None and len(res.obb):
    for pts, c, s in zip(res.obb.xyxyxyxy.tolist(), res.obb.cls.tolist(), res.obb.conf.tolist()):
        objs.append({"class": names[int(c)], "type": "obb", "points": pts, "score": s})
elif getattr(res, "masks", None) is not None and res.masks is not None:
    for pts, c, s in zip(res.masks.xy, res.boxes.cls.tolist(), res.boxes.conf.tolist()):
        objs.append({"class": names[int(c)], "type": "polygon", "points": pts.tolist(), "score": s})
else:
    for xyxy, c, s in zip(res.boxes.xyxy.tolist(), res.boxes.cls.tolist(), res.boxes.conf.tolist()):
        objs.append({"class": names[int(c)], "type": "box", "points": [xyxy[:2], xyxy[2:]], "score": s})

with open(args.out, "w") as f:
    json.dump({"objects": objs}, f)
