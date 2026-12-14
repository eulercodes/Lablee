<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/banner-dark.png">
    <img alt="Lablee" src="docs/images/banner-light.png" width="860">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/eulercodes/Lablee/actions/workflows/release.yml"><img alt="build" src="https://github.com/eulercodes/Lablee/actions/workflows/release.yml/badge.svg"></a>
  <a href="https://github.com/eulercodes/Lablee/releases/latest"><img alt="release" src="https://img.shields.io/github/v/release/eulercodes/Lablee?include_prereleases&color=39766D"></a>
  <a href="LICENSE"><img alt="license" src="https://img.shields.io/badge/license-MIT-39766D"></a>
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-55405C">
  <img alt="Qt" src="https://img.shields.io/badge/Qt-6.4%2B-39766D">
  <img alt="platforms" src="https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20macOS-AD7195">
</p>

<p align="center">
  <b>Image annotation for computer vision.</b><br>
  Detection, oriented boxes, 3D cuboids and instance segmentation in one fast native app.
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/main-dark.png">
    <img alt="Lablee main window" src="docs/images/main-light.png" width="900">
  </picture>
</p>

Lablee is a LabelImg replacement written in C++ and Qt 6. It labels images for the common vision tasks, reads and writes the dataset formats trainers expect, pre-labels with your own teacher models, and augments datasets with labels that stay correct.

`annotation` `object-detection` `oriented-bounding-box` `3d-cuboid` `instance-segmentation` `yolo` `pascal-voc` `coco` `dota` `dataset` `augmentation` `knowledge-distillation` `qt6` `cpp` `labelimg-alternative`

## Contents

[Features](#features) | [Install](#install) | [Quick start](#quick-start) | [Tasks](#tasks) | [Formats](#formats) | [Consistency](#dataset-consistency) | [Validation](#validation) | [Large datasets](#large-datasets) | [3D](#3d-annotations-what-they-are-and-are-not) | [Hotkeys](#hotkeys) | [Teacher models](#teacher-models-and-auto-labeling) | [Augmentation](#augmentation) | [Themes](#themes) | [Build from source](#build-from-source) | [Project layout](#project-layout) | [Limits](#known-limits) | [Contributing](#contributing)

## Features

- **Five annotation tasks** in one app: object detection, 3D object detection (cuboids), oriented object detection, instance segmentation, and combined detection plus segmentation (the YOLO `*-seg` workflow).
- **Eight dataset formats**: YOLO (detection, segmentation, OBB, cuboid keypoints), Pascal VOC, DOTA, COCO, plus a lossless native JSON sidecar. Train, validation and test split export with a ready `data.yaml`.
- **Teacher models**: pre-label with a local command in its own Python virtual environment, or with a remote HTTP API using headers, bearer tokens or query keys. Predictions keep their confidence for review.
- **32 augmentations** with presets, per-transform probability, live preview, and labels that follow the pixels (including clipping, mirrored corner order, Mosaic and MixUp).
- **Hotkeys you can rebind**, with conflict detection and JSON import and export.
- **System, light and dark themes** built from a restrained warm palette.
- **Native and small**: C++17, Qt 6, no Python runtime needed to annotate. AppImage for Linux (x86_64 and aarch64), zip for Windows, DMG for macOS.
- **Safe class management**: add, rename, delete, merge or reorder classes with every label file renumbered.
- **Know where you are**: per-image annotation counts, labeled and not labeled status, and a filter that A and D respect.
- **Dataset consistency**: atomic writes, a versioned canonical record per image, detection of outside edits and concurrent sessions, no reliance on file timestamps.
- **Validation**: invalid coordinates, degenerate shapes, bad class ids, duplicates, missing and orphan pairs, corrupt files, and train/val/test leakage, with safe automatic fixes and a headless CLI for CI.
- **Built for big folders**: image cache, background decoding with prefetch, disk-cached thumbnails in a virtual file list, and background export, augmentation and validation jobs.

## Install

Download the latest build from the [Releases page](https://github.com/eulercodes/Lablee/releases).

| Platform | File | Notes |
|---|---|---|
| Linux x86_64 / aarch64 | `Lablee-<version>-<arch>.AppImage` | `chmod +x` it and run it. Add it to your launcher with `--install-desktop-entry`. |
| Windows 10/11 x64 | `Lablee-<version>-win64.zip` | Unzip and run `lablee.exe`. |
| macOS (Apple silicon) | `Lablee-<version>-macos.dmg` | Unsigned: right click the app and choose Open the first time. |

<details>
<summary>Linux notes</summary>

```
chmod +x Lablee-<version>-x86_64.AppImage
./Lablee-<version>-x86_64.AppImage                          # run
./Lablee-<version>-x86_64.AppImage --install-desktop-entry  # menu entry and icon (needed for the icon on Wayland docks)
./Lablee-<version>-x86_64.AppImage --remove-desktop-entry   # undo
```

The AppImage bundles Qt's Wayland and X11 plugins. On a Wayland session it prefers Wayland and falls back to X11. Force one with `QT_QPA_PLATFORM=wayland` or `QT_QPA_PLATFORM=xcb`. Systems without FUSE can run it with `APPIMAGE_EXTRACT_AND_RUN=1`.
</details>

## Quick start

1. **Open a folder** of images (Ctrl+U) or drop a folder or image on the window.
2. **Pick the task** in the toolbar. Only the tools for that task are shown.
3. **Add classes** (N). Press 1 to 9 to choose the class used for new shapes.
4. **Draw** with W (box), R (oriented box), P (polygon) or C (cuboid). Move on with D, back with A. Labels are saved automatically.
5. **Export** a train/validation/test dataset with Ctrl+E.

<p align="center">
  <img alt="Empty canvas with logo watermark" src="docs/images/empty.png" width="440">
  <img alt="Dashed crosshair guides while drawing" src="docs/images/crosshair.png" width="440">
</p>

Labels are written to `<images>/labels/<format>/` next to your images, plus a lossless `labels/.lablee/` sidecar that restores every shape exactly. Existing YOLO, VOC and DOTA files are read when you open a folder.

## Tasks

| Task | Tools | Default output |
|---|---|---|
| Object detection | Box | YOLO |
| 3D object detection | Cuboid: drag the front face, then click for depth | YOLO pose with 8 keypoints |
| Oriented object detection | Oriented box: 3 clicks (edge start, edge end, width) | YOLO OBB |
| Instance segmentation | Polygon | YOLO segmentation |
| Detection + segmentation | Polygon and Box | YOLO segmentation and YOLO detection |

All shapes live in one document per image, so switching task never loses annotations. Each writer converts what it can: a polygon becomes its bounding box for YOLO detection, a box becomes a four point polygon for YOLO segmentation.

## Formats

| Format | Read | Write | Notes |
|---|---|---|---|
| YOLO detection | yes | yes | `class cx cy w h`, normalized |
| YOLO segmentation | yes | yes | `class x1 y1 ... xn yn` |
| YOLO OBB | yes | yes | `class x1 y1 ... x4 y4` |
| YOLO pose (cuboid) | yes | yes | `class cx cy w h (x y v) * 8`, `kpt_shape: [8, 3]` in `data.yaml` |
| Pascal VOC XML | yes | yes | `robndbox` for oriented boxes, `polygon` and `cuboid` extensions |
| DOTA | yes | yes | pixel coordinates, four corners |
| COCO JSON | yes | yes | import matches images by file name; polygons, boxes, RLE masks (compressed and uncompressed), `rbox` and `keypoints` |
| Lablee JSON | yes | yes | lossless sidecar, keeps shape types and model scores |

Dataset export (Ctrl+E) builds `images/{train,val,test}`, `labels/{train,val,test}`, `classes.txt` and `data.yaml`. COCO export writes `annotations/instances_<split>.json`.

## Dataset consistency

Lablee does not guess which label file is newest. Each image has one canonical record, the lossless sidecar in `labels/.lablee/<image>.json`, and the per-format files (`labels/yolo/...`) are exports derived from it.

- **Atomic writes**: every label, sidecar, `classes.txt`, `data.yaml` and report is written to a temporary file in the same folder and renamed into place, so a crash or full disk leaves the old complete file or the new complete file, never a truncated one.
- **Versioned record**: the sidecar stores a revision number, the image's byte length and size, and the SHA-256 of every export written with it. The sidecar is written first and acts as the commit record for the exports.
- **Outside edits**: if an export no longer matches its recorded hash (another tool or a script edited it), opening the image asks whether to keep Lablee's version or import the external file. Either choice is followed by a save that makes every file agree again.
- **Concurrent sessions**: a save is refused when another session saved a newer revision since you loaded the image. You choose to overwrite or reload.
- **Damaged sidecar**: an unreadable sidecar falls back to the export files and is rewritten on the next save. A replaced image (different size or length) is flagged.
- **Without a sidecar** (Output formats, sidecar off): the source is the first enabled format that has a file, in the listed order. Outside edits cannot be detected in that mode.

## Validation

Tools > Validate dataset (Ctrl+Shift+V) checks the whole project in the background, lists findings, jumps to the offending annotation on double click, applies the safe fixes, and saves the report as JSON, CSV or text.

<p align="center">
  <img alt="Validation dialog" src="docs/images/validate.png" width="760">
</p>

| Check | Code | Auto fix |
|---|---|---|
| Coordinates outside the image | `coord-out` | clamp boxes and polygons (rotated shapes would distort, so they are only reported) |
| Empty or degenerate shapes, non-finite numbers | `degenerate` | remove |
| Self-intersecting polygons | `degenerate` (warning) | no |
| Class ids outside the class list, unknown class names | `class-invalid` | no |
| Duplicate annotations (same class, IoU at least 0.95) | `duplicate` | remove the later one |
| Same shape with different classes | `class-conflict` | no |
| Malformed lines, wrong value counts, bad XML or JSON | `label-line-invalid`, `file-corrupt` | no |
| Unreadable or unsupported images | `image-unreadable` | no |
| Images without labels, label files without images, partial format sets | `pair-missing-label`, `pair-orphan-label`, `pair-partial` | no |
| Labels edited outside Lablee, replaced images | `label-external-edit`, `image-changed` | no |

**Exported datasets** (`images/<split>/`, `labels/<split>/` or `annotations/instances_<split>.json`): Validate exported dataset adds pairs per split, class ids against `data.yaml`, identical images in different splits (`split-leak`, by content hash), the same file name in several splits, empty splits, classes missing from validation or test, and strong class imbalance between splits.

**Headless, for scripts and CI**:

```
lablee --validate path/to/images [--fix] [--json]
lablee --validate-dataset path/to/dataset --format yolo [--json]
```

Exit status is 0 when clean, 1 when errors remain, 2 on usage problems.

## Large datasets

- **Image cache**: decoded images are kept in an LRU cache with a memory budget (Settings > Image cache size, default 512 MB). A file replaced on disk never serves stale pixels.
- **Background decoding and prefetch**: moving to another image decodes it on a worker thread and prefetches the next two and the previous one, so the window never freezes on a large file.
- **Thumbnails**: the image list is a virtual view that only creates rows you scroll to, and thumbnails are generated lazily on two background threads and cached on disk. JPEGs use scaled decoding.
- **Background jobs**: dataset export, augmentation, validation, fixes, COCO import and class renumbering run on a worker thread on their own copy of the project, with progress and Cancel.

Measured in the test suite on the build machine: a 12 MP JPEG decodes in about 64 ms, its 64 px thumbnail in about 22 ms, a cached image returns in microseconds, and a 3000 image folder is scanned in about 14 ms. Folders of hundreds of thousands of images have not been tested, and validation and export still read every label file.

## 3D annotations: what they are and are not

Lablee's cuboids are **projected**: eight points in image pixel coordinates (a front face and a back face). They describe how a 3D box looks in this one image. They are marked as such in every format that can carry it: `"geometry": "projected-2d"` in the Lablee JSON, `cuboid_geometry` in COCO, `calibrated_3d: false` in the sidecar, and 8 keypoints in the YOLO pose export. A model trained on them predicts 2D keypoints, not metric 3D boxes.

Not stored and not exported: camera intrinsics, extrinsics, 3D dimensions, yaw, depth, world coordinates, point clouds, and formats such as KITTI, nuScenes or Objectron. Calibrated 3D annotation needs the camera model for every image (or a sensor rig), a 3D box parameterization (center, size, rotation in a camera or world frame), and a way to label against depth or LiDAR. That is a separate feature, not an extension of this one.

## Hotkeys

Every action is rebindable under Settings > Keyboard shortcuts (Ctrl+K).

<details>
<summary>Default shortcuts</summary>

| Key | Action | Key | Action |
|---|---|---|---|
| Ctrl+U | Open directory | V | Select and edit |
| Ctrl+O | Open image | W | Bounding box |
| Ctrl+S | Save | R | Oriented box |
| Ctrl+E | Export dataset | P | Polygon |
| A / D | Previous / next image | C | 3D cuboid |
| 1 to 9 | Choose class (re-classes the selection in Select mode) | N | Add class |
| Del | Delete selected | Ctrl+D | Duplicate |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo | Esc | Cancel current shape |
| Return | Close polygon | Tab / Shift+Tab | Next / previous annotation |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom in / out / fit | Ctrl+Shift+T | Cycle theme |
| F | Toggle fill | T | Toggle labels |
| Ctrl+L | Auto-label with a teacher model | Ctrl+G | Augment dataset |
| Ctrl+Shift+V | Validate dataset | Alt+Up / Alt+Down | Move the current class up or down |

Mouse: the wheel zooms at the cursor, middle button or Alt+drag pans, right click cancels a shape or deletes a polygon vertex, Ctrl+click on a selected polygon edge inserts a vertex. The round handle above an oriented box rotates it. Drawing tools show dashed guide lines through the cursor.
</details>

## Teacher models and auto-labeling

<p align="center">
  <img alt="Teacher models dialog" src="docs/images/models.png" width="720">
</p>

Tools > Teacher models defines reusable profiles. Tools > Auto-label (Ctrl+L) runs one over the current image, all unlabeled images, or all images. Predictions are saved with their confidence and drawn with it, so you can review and correct them before training a student model.

- **Local**: an optional virtual environment folder, setup commands run on demand with a live log (`{sys_python} -m venv {venv}`, `{python} -m pip install ...`), a command template, and environment variables. The venv's `python` and `bin` or `Scripts` folder go first on `PATH`. Commands run without a shell. Placeholders: `{python} {sys_python} {venv} {image} {output} {conf} {classes} {workdir}`. Without `{output}` the command's stdout is used. Output can be Lablee JSON (with scores) or YOLO, YOLO-seg, YOLO-OBB, VOC or DOTA files.
- **Remote**: URL, method, multipart, base64 JSON or raw body, arbitrary headers (`Authorization: Bearer ${MY_KEY}`, `x-api-key: ...`), extra fields, and `${ENV}` in the URL for query keys. Responses can be Lablee JSON or the usual detector shapes (`predictions`, `detections`, `bbox`, `x1..y2`, `xmin..ymax`, center `x,y,width,height`, polygons, `rbox`).
- **Secrets**: write `${ENV_NAME}` and set the variable in your shell. Missing variables are reported by name. A literal key is allowed but saved in plain text in the settings file, and the dialog warns about it.

`examples/teacher_mock.py` and `examples/mock_server.py` are what the tests use. `examples/teacher_ultralytics.py` is a ready teacher for Ultralytics detect, segment and OBB weights (it needs PyTorch and has not been run in CI).

## Augmentation

<p align="center">
  <img alt="Augmentation dialog with preview" src="docs/images/augment.png" width="720">
</p>

Tools > Augment dataset (Ctrl+G) offers 32 transforms with per-transform probability and ranges, light, medium and heavy presets, pipeline save and load as JSON, and a live preview with the labels drawn on the result.

| Group | Transforms |
|---|---|
| Geometry | horizontal and vertical flip, rotate 90/180/270, rotate, scale, translate, shear, perspective, random resized crop |
| Color | brightness, contrast, saturation, hue, gamma, grayscale, invert, solarize, posterize, histogram equalization, channel shuffle |
| Weather and light | fog, vignette, random shadow |
| Noise and blur | gaussian noise, salt and pepper, gaussian blur, motion blur, sharpen, JPEG compression |
| Occlusion | cutout |
| Multi-image | MixUp, Mosaic |

Geometric transforms move labels with the pixels: polygons are clipped, boxes are re-fitted and clipped, and mirrored cuboids and oriented boxes keep their corner order. Output is `images/`, `labels/` in the chosen format, `classes.txt` and `data.yaml`.

## Themes

System, Light and Dark (View > Theme). Colors follow `application-color-and-styling-guide.md`: warm ivory and layered charcoal surfaces, heritage teal for primary actions, focus rings and active tools, plum for selection, no glow or gradients in the interface. One deliberate deviation: `#39766D` only reaches 2.85:1 on the dark card color, so dark mode uses `#4C9E92` (4.7:1) for teal text, focus rings and active outlines. Button fills stay `#39766D`.

## Build from source

Requirements: CMake 3.21+, a C++17 compiler, Qt 6.4+ (Widgets, Svg, Network).

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build        # formats, consistency, RLE, validation, scale, augmentation, model runner, GUI, UX audit, planning
./build/lablee [folder-or-image]
```

On Debian or Ubuntu: `sudo apt install cmake ninja-build qt6-base-dev qt6-svg-dev libgl1-mesa-dev`.

<details>
<summary>Packages</summary>

```
scripts/build-appimage.sh                                   # Linux, writes dist/Lablee-<v>-<arch>.AppImage
scripts/build-windows.ps1 -QtDir C:\Qt\6.8.3\msvc2022_64    # dist\Lablee-<v>-win64.zip
scripts/build-macos.sh                                      # dist/Lablee-<v>-macos.dmg
```

`.github/workflows/release.yml` builds all of them and attaches them to a GitHub release when you push a `v*` tag. See [docs/RELEASING.md](docs/RELEASING.md).

The AppImage script needs `qt6-wayland` on the build machine to bundle the Wayland platform plugin, and warns when it is missing.
</details>

<details>
<summary>Icons and naming</summary>

`scripts/make_icons.py <logo.png>` regenerates every size from the master logo: PNGs for the window and taskbar (embedded in the executable), `lablee.ico` for Windows (embedded through `lablee.rc`), `lablee.icns` for macOS, and the hicolor PNG set for the Linux desktop file and AppImage. Toolbar icons are SVGs in `resources/icons/tools/`, tinted at runtime to match the theme. On Wayland desktops the dock icon comes from the desktop entry, hence `--install-desktop-entry`.

The app id `io.lablee.Lablee` is used for the desktop file, icon names and window class. Rename it in `packaging/linux/`, `CMakeLists.txt` and `src/main.cpp` if you publish under your own domain.
</details>

## Roadmap and planning

The task roadmap (image classification, semantic segmentation, keypoints, video, tracking, point clouds and more) is in [docs/ROADMAP.md](docs/ROADMAP.md). A task counts as supported only when its annotation UI, data model, validation, project workflow, import/export, tests and docs all exist. How the roadmap maps to GitHub milestones, labels, issues and releases is in [docs/PLANNING.md](docs/PLANNING.md).

## Project layout

```
src/core/      annotation model, project and canonical sidecar, validator, image cache and loader, thumbnails, job runner
src/formats/   dataset readers and writers (YOLO, VOC, DOTA, COCO, native JSON)
src/aug/       augmentation catalog, transforms, dataset job
src/ai/        teacher model profiles and runner (local venv commands, remote HTTP)
src/ui/        canvas, main window, hotkeys, theme, dialogs
tests/         formats, consistency, RLE (pycocotools fixtures), validation, scale, augmentation, model runner, GUI, UX and theme audit
packaging/     desktop file, AppStream data, Windows resources, macOS plist
scripts/       icon generation and per-platform packaging
examples/      teacher scripts and a mock server
```

## Known limits

- 3D cuboids are projected image coordinates, not calibrated 3D (see above).
- COCO RLE masks are converted to polygons: only each blob's outer contour is kept, so holes are lost, and the outline is simplified to about one pixel. Lablee has no raster mask editing, and it exports polygons, not RLE.
- Outside-edit detection needs the sidecar. YOLO reading skips malformed lines, so a fix that rewrites such a file drops them (the validator reports them first).
- Rotated boxes and cuboids that stick out of the image are reported but not clamped automatically.
- Remote HTTPS needs a working TLS backend (OpenSSL libraries on Linux).
- Windows and macOS builds come from the scripts and CI workflow. The Linux build, all eight test suites, shellcheck on the scripts and the AppImage launch (X11 and Wayland) are verified; Windows has not been run by the author.

## Contributing

Contributions are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) first, and follow the [Code of Conduct](CODE_OF_CONDUCT.md). Report security problems privately as described in [SECURITY.md](SECURITY.md). Changes are listed in [CHANGELOG.md](CHANGELOG.md). AI coding assistants should read [AGENTS.md](AGENTS.md); an overview for language models is in [llms.txt](llms.txt).

## License

MIT, see [LICENSE](LICENSE). Lablee is inspired by [LabelImg](https://github.com/HumanSignal/labelImg) and shares no code with it.
