# AGENTS.md

Guidance for AI coding assistants working in this repository. Humans should read [CONTRIBUTING.md](CONTRIBUTING.md).

## What this is

Lablee is a C++17 and Qt 6 desktop app (Widgets, Svg, Network) for annotating images: boxes, oriented boxes, polygons and 3D cuboids, with dataset format conversion, teacher-model auto-labeling and augmentation. Minimum Qt is 6.4.

## Commands

```
cmake -S . -B build -G Ninja
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure   # 4 suites, about 7 s
./build/test_ui   # with LABLEE_SHOT_DIR=/tmp/x it also writes screenshots
shellcheck scripts/*.sh
```

Always build and run the tests after a change. Do not claim something works without running it.

## Architecture

- `src/core` Annotation model, Project (canonical sidecar, revisions, hashes), Validator, FileUtil (atomic writes), ImageCache/ImageLoader/Thumbnails, JobRunner. No widget code.
- `src/formats` all readers and writers in `Formats.cpp`, selected by string id (`yolo`, `yolo-seg`, `yolo-obb`, `yolo-cuboid`, `voc`, `dota`, `coco`, `lablee`).
- `src/aug` `augCatalog()` lists transforms, `applyStep()` implements them, `augment()` runs a pipeline, `runAugmentJob()` writes a dataset.
- `src/ai` `ModelProfile` and `ModelRunner`: local commands (no shell, placeholders substituted per token) and remote HTTP (`${ENV}` expansion for secrets).
- `src/ui` Canvas (all mouse interaction and painting), MainWindow (actions, docks, project flow), HotkeyManager, Theme, dialogs.

Coordinates are image pixels everywhere. Shape point layouts are documented at the top of `Annotation.h`: Box has 2 points, OrientedBox 4 (TL, TR, BR, BL), Polygon N, Cuboid 8 (front face then back face).

## Rules that prevent past bugs

- UI: no hard-coded colors and no widget-level `setStyleSheet()`. Use `Theme` tokens, global style rules, or a dynamic `role` property. Fusion draws checkbox boxes too faintly in dark mode, so indicators are styled in `Theme.cpp`; keep that. Size windows with `fitToScreen()`. Run `ux_audit` after any UI change.
- Roadmap work follows `docs/ROADMAP.md` and `docs/PLANNING.md`: a task is supported only when UI, data model, validation, project workflow, import/export, tests and docs all exist. Edit the roadmap and `.github/planning/`, not generated issues, and run `scripts/github_setup.py --check`.

- Never pick a label source by modification time. `Project::loadDocWith()` uses the sidecar, then format order. Writes go through `writeFileAtomic()`; the sidecar is written before the exports.
- Anything long-running goes through `runJob()` on a `Project` copy, never on the UI thread. `Project`, `LabelSet` and `ImageDoc` are value types: copy, do not share.
- Loading must not invent classes when validating or fixing: set `LabelSet::extendOnRead = false` for those paths.
- The cuboid is a projected 2D annotation. Do not add 3D or calibrated claims to code, UI text or docs.
- Images load asynchronously now: after `openPath()` or `loadIndex()` tests must wait for `Canvas::hasImage()` or the window title.

- Label files go to `labels/<format>/` always. Formats share the `.txt` extension and would overwrite each other in one folder.
- A mirror transform must reorder OBB and cuboid corners (`xform()` in `Augment.cpp`), or keypoint semantics break.
- Any geometric change to a shape must also clip it to the image or the target tile.
- Do not name identifiers `near`, `far`, `min` or `max`: `windows.h` defines them as macros (CMake already sets `NOMINMAX` for MSVC, but `near` and `far` remain).
- Qt 6.4 compatibility: no `QStyleHints::colorScheme` without a `QT_VERSION_CHECK` guard.
- Deleting or merging a class must renumber every label file. Use `Project::removeClass`, never edit `labels.names` directly.
- In `tests/test_ui.cpp` the `action()` helper triggers the action. Looking up whether an action exists must not trigger it (a modal dialog hangs the test).
- Secrets are written as `${ENV_NAME}` and expanded at run time. Never log or persist expanded values.
- `QProcess` commands are split with `QProcess::splitCommand` first and placeholders substituted afterwards, so paths with spaces are safe. Do not route them through a shell.
- Keep PNG screenshots in `docs/images` small (optimize before committing).

## Style

C++17, four spaces, about 120 columns, namespace `lablee`. Comments explain why. No emojis in code, docs or UI strings. Avoid em dashes in documentation. Match the tone and layout of existing files.

## Definition of done

Code builds on Linux, tests pass headless, new behavior has a test, `CHANGELOG.md` has an entry under Unreleased, and the README is updated when something user-visible changes. Packaging scripts and the CI workflow cannot be fully tested on Linux, so say plainly what was and was not run.
