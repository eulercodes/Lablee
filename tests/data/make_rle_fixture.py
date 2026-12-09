#!/usr/bin/env python3
"""Regenerates coco_rle.json: ground-truth RLE masks encoded by pycocotools (pip install pycocotools numpy).
Each annotation carries `mask_b64`, the row-major packed bits of the source mask, so the C++ decoder can be
compared bit for bit."""
import base64
import json

import numpy as np
from pycocotools import mask as M

rng = np.random.default_rng(7)


def disc(h, w, cy, cx, r):
    y, x = np.ogrid[:h, :w]
    return ((y - cy) ** 2 + (x - cx) ** 2 <= r * r).astype(np.uint8)


def rect(h, w, y0, x0, y1, x1):
    m = np.zeros((h, w), np.uint8)
    m[y0:y1, x0:x1] = 1
    return m


cases = []
cases.append(("rect", rect(90, 120, 10, 20, 60, 100)))
cases.append(("disc", disc(100, 100, 50, 50, 30)))
cases.append(("two blobs", np.maximum(rect(80, 140, 5, 5, 30, 40), disc(80, 140, 50, 100, 18))))
cases.append(("L shape", np.maximum(rect(100, 100, 10, 10, 90, 30), rect(100, 100, 70, 10, 90, 80))))
cases.append(("ring with hole", (disc(100, 100, 50, 50, 40) - disc(100, 100, 50, 50, 20)).astype(np.uint8)))
cases.append(("touches border", rect(60, 60, 0, 0, 60, 15)))
cases.append(("thin line", rect(50, 200, 25, 10, 26, 190)))
cases.append(("full", np.ones((30, 40), np.uint8)))
cases.append(("empty", np.zeros((30, 40), np.uint8)))
noise = (rng.random((64, 64)) > 0.5).astype(np.uint8)
cases.append(("noise", noise))
tall = np.zeros((400, 37), np.uint8)
tall[3:390, 5:30] = 1
cases.append(("tall rect", tall))

images, anns = [], []
for i, (name, m) in enumerate(cases):
    h, w = m.shape
    images.append({"id": i + 1, "file_name": f"img{i + 1}.png", "width": w, "height": h})
    rle = M.encode(np.asfortranarray(m))
    seg = {"size": [h, w], "counts": rle["counts"].decode("ascii")}
    if name == "rect":  # also cover the uncompressed list form
        flat = m.flatten(order="F")
        counts, cur, run = [], 0, 0
        for v in flat:
            if v == cur:
                run += 1
            else:
                counts.append(run)
                cur = int(v)
                run = 1
        counts.append(run)
        seg = {"size": [h, w], "counts": counts}
    anns.append({
        "id": i + 1, "image_id": i + 1, "category_id": 1, "iscrowd": 1,
        "segmentation": seg,
        "area": int(M.area(rle)), "bbox": [float(v) for v in M.toBbox(rle)],
        "name": name, "mask_b64": base64.b64encode(np.packbits(m.flatten()).tobytes()).decode("ascii"),
    })
json.dump({"images": images, "annotations": anns, "categories": [{"id": 1, "name": "thing"}]},
          open("coco_rle.json", "w"))
print(len(cases), "cases written")
