# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [0.1.21] - 2026-12-09

### Added
- Dataset consistency: atomic writes everywhere, a versioned canonical sidecar (revision, image size, SHA-256 of each export), detection of labels edited outside Lablee, refusal to overwrite a newer revision saved by another session, graceful fallback from a damaged sidecar.
- COCO RLE segmentation import (compressed and uncompressed counts), verified bit for bit against pycocotools, converted to polygons.
- Dataset validation: coordinates, degenerate shapes, class ids, duplicates, missing and orphan pairs, corrupt files, split leakage and imbalance; safe automatic fixes; report export; `lablee --validate` and `--validate-dataset` for CI.
- Large dataset support: LRU image cache, asynchronous decoding with prefetch, virtual image list with disk-cached thumbnails, background jobs with progress and cancel for export, augmentation, validation, COCO import and class renumbering.
- Projected 3D cuboids are labeled as such in the UI and in the Lablee JSON, COCO and sidecar metadata.

### Changed
- The label source is no longer chosen by file modification time. The sidecar is canonical; without one the first enabled format wins.
- Opening a YOLO file no longer invents placeholder classes when validating or fixing, so out-of-range class ids stay visible.

## [0.1.0] - 2026-12-07

First release.

### Added
- Annotation tasks: object detection, 3D object detection (cuboids), oriented object detection, instance segmentation, and combined detection plus segmentation.
- Formats: YOLO detection, segmentation, OBB and cuboid keypoints, Pascal VOC, DOTA, COCO (read and write), and a lossless Lablee JSON sidecar.
- Dataset export with train, validation and test split, `data.yaml` and `classes.txt`.
- Teacher models: local commands with per-profile virtual environments and setup steps, remote HTTP endpoints with headers, bearer tokens and query keys, confidence-aware auto-labeling.
- 32 augmentations with presets, preview, probability and ranges, and label-correct geometry including Mosaic and MixUp.
- Rebindable hotkeys with conflict detection, import and export.
- System, light and dark themes following the styling guide.
- Class add, rename, delete and merge with renumbering across all label files.
- Dashed crosshair guides, logo watermark on the empty canvas, zoom, pan, undo and redo.
- AppImage (x86_64 and aarch64), Windows zip and macOS dmg build scripts and a GitHub Actions workflow.
- Linux `--install-desktop-entry` for launcher and Wayland dock icons.
