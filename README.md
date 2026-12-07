# Lablee

Source and releases: https://github.com/eulercodes/Lablee

Image annotation tool in C++ and Qt 6. A modern replacement for LabelImg that covers detection, oriented boxes, 3D cuboids and segmentation in one app.

## Tasks

Pick the task in the toolbar. Each task shows only the tools it needs.

| Task | Tools | Default output |
|---|---|---|
| Object detection | Box | YOLO |
| 3D object detection | Cuboid (drag the front face, click for depth) | YOLO pose with 8 keypoints |
| Oriented object detection | Oriented box (3 clicks: edge start, edge end, width) | YOLO OBB |
| Instance segmentation | Polygon | YOLO segmentation |
| Detection + segmentation | Polygon and Box | YOLO segmentation + YOLO detection |

All shapes live in one image document, so switching task never loses annotations. Every writer converts what it can: a polygon becomes its bounding box for YOLO detection, a box becomes a 4 point polygon for YOLO segmentation.

## Formats

| Format | Read | Write | Notes |
|---|---|---|---|
| YOLO detection | yes | yes | `class cx cy w h`, normalized |
| YOLO segmentation | yes | yes | `class x1 y1 ... xn yn` |
| YOLO OBB | yes | yes | `class x1 y1 ... x4 y4` |
| YOLO pose (cuboid) | yes | yes | `class cx cy w h (x y v) * 8`, `kpt_shape: [8, 3]` in data.yaml |
| Pascal VOC XML | yes | yes | `robndbox` for oriented boxes (roLabelImg style), `polygon` and `cuboid` extensions |
| DOTA | yes | yes | pixel coordinates, 4 corners |
| COCO JSON | yes | yes | import matches images by file name; export is a dataset export; `segmentation`, plus `rbox` (oriented) and `keypoints` (cuboid) |
| Lablee JSON | yes | yes | lossless sidecar in `labels/.lablee/` |

Labels are written to `<images>/labels/<format>/` on every save and when you move to another image. Change the output directory with Ctrl+Shift+O and the enabled formats under Settings > Output formats.

**Export dataset** (Ctrl+E) builds an Ultralytics style tree with a train/val/test split, `data.yaml` and copied images. COCO export writes `annotations/instances_<split>.json`.

## Hotkeys

Every action is rebindable under Settings > Keyboard shortcuts (Ctrl+K), with conflict detection and JSON import/export. Defaults:

| Key | Action | Key | Action |
|---|---|---|---|
| Ctrl+U | Open directory | V | Select / edit |
| Ctrl+O | Open image | W | Bounding box |
| Ctrl+S | Save | R | Oriented box |
| Ctrl+E | Export dataset | P | Polygon |
| A / D | Previous / next image | C | 3D cuboid |
| 1 to 9 | Pick class (re-classes the selection in Select mode) | N | Add class |
| Del | Delete selected | Ctrl+D | Duplicate |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo | Esc | Cancel current shape |
| Return | Close polygon | Tab / Shift+Tab | Next / previous annotation |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom in / out / fit | Ctrl+Shift+T | Cycle theme |
| F | Toggle fill | T | Toggle labels |
| Ctrl+L | Auto-label with a teacher model | Ctrl+G | Augment dataset |

Mouse: wheel zooms at the cursor, middle button or Alt+drag pans, right click cancels a shape or deletes a polygon vertex, Ctrl+click on a selected polygon edge inserts a vertex. The round handle above an oriented box rotates it. Drawing tools show dashed guide lines through the cursor (dark underlay, light dashes, visible on any image). With no image loaded the canvas shows a greyscale logo and a hint.

## Themes

System, Light and Dark (View > Theme). Colors follow `application-color-and-styling-guide.md`: warm ivory and layered charcoal surfaces, heritage teal for primary actions, focus rings and active tools, plum for selection, dusty rose and burnt orange kept as accents, no glow or gradients in the interface. One deliberate deviation: `#39766D` only reaches 2.85:1 on the dark card color, so dark mode uses `#4C9E92` (4.7:1) for teal text, focus rings and active outlines. Button fills stay `#39766D`. System follows the OS on Qt 6.5 and newer; on Qt 6.4 it reads the OS palette at startup.

## Teacher models and auto-labeling (distillation)

Tools > Teacher models defines reusable profiles. Tools > Auto-label (Ctrl+L) runs one over the current image, all unlabeled images, or all images, then you review and correct the predictions (each keeps its confidence, shown next to the label) before exporting a dataset for the student.

- **Local**: an optional virtual environment folder, setup commands (`{sys_python} -m venv {venv}`, `{python} -m pip install ...`) run on demand with a live log, a command template, and environment variables. The venv's `python` and `bin`/`Scripts` folder are put first on `PATH`. Placeholders: `{python} {sys_python} {venv} {image} {output} {conf} {classes} {workdir}`. Commands run without a shell. If the command has no `{output}`, its stdout is used. Output can be Lablee JSON (with scores) or YOLO, YOLO-seg, YOLO-OBB, VOC or DOTA files.
- **Remote**: URL, method, body as multipart, base64 JSON or raw bytes, arbitrary headers (`Authorization: Bearer ${MY_KEY}`, `x-api-key: ...`), extra fields, and `${ENV}` in the URL for query keys. Responses can be Lablee JSON or the usual detector shapes (`predictions`, `detections`, `bbox`, `x1..y2`, `xmin..ymax`, center `x,y,width,height`, polygons, `rbox`).
- **Secrets**: write `${ENV_NAME}` and set the variable in your shell. Missing variables are reported by name. A literal key is allowed but saved in plain text in the settings file, and the dialog warns about it.

`examples/teacher_mock.py` and `examples/mock_server.py` are what the tests use. `examples/teacher_ultralytics.py` is a ready teacher for Ultralytics detect, segment and OBB weights (written but not run here, because it needs PyTorch).

## Augmentation

Tools > Augment dataset (Ctrl+G) offers 32 transforms with per-transform probability and ranges, presets (light, medium, heavy), save and load of pipelines as JSON, and a live preview with the labels drawn on the result.

- Geometry: horizontal and vertical flip, rotate 90/180/270, rotate, scale, translate, shear, perspective, random resized crop. Labels move with the pixels (polygons are clipped, boxes are re-fitted and clipped, mirrored cuboids and oriented boxes keep their corner order).
- Color: brightness, contrast, saturation, hue, gamma, grayscale, invert, solarize, posterize, histogram equalization, channel shuffle.
- Weather and light: fog, vignette, random shadow.
- Noise and blur: gaussian noise, salt and pepper, gaussian blur, motion blur, sharpen, JPEG compression.
- Occlusion: cutout.
- Multi-image: MixUp and Mosaic.

Output is `images/`, `labels/` in the chosen format, `classes.txt` and `data.yaml`.

## Build

Requirements: CMake 3.21+, a C++17 compiler, Qt 6.4+ (Widgets, Svg).

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build        # format round trips + headless GUI smoke test
./build/lablee [folder-or-image]
```

Packages:

```
scripts/build-appimage.sh            # Linux x86_64 or aarch64, writes dist/Lablee-<v>-<arch>.AppImage
scripts/build-windows.ps1 -QtDir C:\Qt\6.8.1\msvc2022_64   # dist\Lablee-<v>-win64.zip
scripts/build-macos.sh               # dist/Lablee-<v>-macos.dmg
```

`.github/workflows/release.yml` builds all of them and attaches them to a GitHub release when you push a `v*` tag.

## Icons and naming

`scripts/make_icons.py <logo.png>` regenerates every size from the master logo: PNGs for the window and taskbar icon (embedded in the executable), `lablee.ico` for Windows (embedded through `lablee.rc`, which drives the exe, taskbar and Start menu icon), `lablee.icns` for macOS, and the hicolor PNG set for the Linux desktop file and AppImage. Toolbar tool icons are SVGs in `resources/icons/tools/`, tinted at runtime to match the active theme.

The name is "Lablee" in the window title, application and display name, desktop file, AppStream data, Windows resources, macOS bundle and AppImage file name.

On Linux, X11 taskbars use the window icon directly. Wayland desktops (GNOME, KDE) look the icon up from the desktop entry, which an AppImage does not install by itself. Run once:

```
./Lablee-0.1.0-x86_64.AppImage --install-desktop-entry     # remove with --remove-desktop-entry
```

or use an AppImage integration tool such as AppImageLauncher or Gear Lever.

The app id `io.lablee.Lablee` is used for the desktop file, icon names and window class. Rename it in `packaging/linux/`, `CMakeLists.txt` and `src/main.cpp` if you publish under your own domain.

## Wayland

The AppImage bundles Qt's Wayland platform plugin and its shell, decoration and graphics plugins. On a Wayland session Lablee prefers Wayland and falls back to X11 instead of aborting. Force one with `QT_QPA_PLATFORM=wayland` or `QT_QPA_PLATFORM=xcb`. The build script warns when the build machine lacks `qt6-wayland`.

## Known limits

- 3D cuboids are 2D image annotations (8 projected corners). There is no camera calibration or point cloud support, so KITTI and Objectron style 3D export is not included.
- COCO import decodes polygons, boxes, `rbox` and 8-point `keypoints`. RLE masks are imported as boxes.
- Remote HTTPS needs a working TLS backend (OpenSSL libraries on Linux).
- Windows and macOS builds come from the scripts and CI workflow and have not been run on those systems. Linux build, all four test suites, shell scripts (shellcheck) and the AppImage launch were verified.
