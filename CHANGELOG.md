# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.23] - 2026-12-13

Project basics release.

### Added
- The image list shows, per image, its annotation count ("3 objects"), "background" for a labeled image with no objects, or "not labeled". Counts load in the background and refresh when you save. The status bar shows the count for the open image.
- Image filter: All, Not labeled, Labeled, With problems (taken from the last validation). A and D move within the filtered list, and the labeled/not labeled choice is remembered per folder.
- Reorder classes: move up and down in the Classes dock (Alt+Up and Alt+Down). Class ids are positions, so every label file, sidecar and `classes.txt` is renumbered as a cancellable background job.
- `scripts/smoke-test.sh` and CI smoke steps for the AppImages, the Windows zip and the macOS app: the binary must start, report its version, accept a clean project and reject a broken one. The Windows and macOS steps are non-blocking until they have passed once.
- Windows: `--version`, `--help` and `--validate` now print to the console they were started from.

### Changed
- Secondary text on the window background uses `#6F6870` in light mode (4.5:1) instead of the guide's `#777078` (3.8:1 there). The guide's gray is unchanged on cards.
- Interface widgets have object names (`taskBox`, `imageFilter`, `imageList`), which tests and assistive tools can use.

## [0.1.22] - 2026-12-11

UX and theme audit release.

### Added
- UX and theme audit (`tests/ux_audit.cpp`, runs in ctest): renders every window and dialog in light and dark and checks text contrast on real pixels, palette pairs, empty checkbox indicators, clipped widgets, hard-coded styles, keyboard focus visibility, dialog fit on small screens, large-font layout, and runtime theme switching. Developers can write every rendering with `LABLEE_SHOT_DIR` and try other fonts with `LABLEE_AUDIT_FONT`.
- "Open folder..." button on the empty canvas.
- Planning structure: `docs/ROADMAP.md`, `docs/PLANNING.md`, `scripts/github_setup.py` (labels, milestones and issues generated from the roadmap), a roadmap issue form, a stricter pull request template, Dependabot for workflow actions, and CODEOWNERS.

### Fixed
- Drawing with no classes defined created a shape with a phantom class `class_0`. Lablee now asks for a class first, and tools prompt for one.
- Checkboxes and radio buttons had an almost invisible box in dark mode (1.2:1). Indicators are now drawn from theme tokens, in forms and in table rows.
- Buttons lost their keyboard focus ring under the theme style sheet.
- Dialogs larger than the screen: sizes are clamped to the usable screen, the Models editor scrolls, and the Augment table shows every column without horizontal scrolling at its intended size.
- Augment parameter fields were clipped (their prefixes were cut off).
- The Models warning color was hard-coded and failed contrast in light mode; it is now a theme color (4.5:1 in both themes).
- Models dialog fields did not line up between the common, local and remote forms.
- Hotkey registry kept pointers to actions of destroyed windows.
- `lablee --version` and `--help` needed a display; they now work over SSH and in CI.
- `.github/dependabot.yml` was rejected by GitHub (an unquoted `area: ci` label parsed as a mapping). `scripts/github_setup.py --check` now validates the `.github` YAML files.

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
