# Contributing to Lablee

Thanks for helping. This guide covers how to build, test and change the code, and what a good pull request looks like.

## Ground rules

- Be kind. The [Code of Conduct](CODE_OF_CONDUCT.md) applies everywhere in this project.
- Open an issue before large changes (a new task type, a new file format family, UI restructuring) so we can agree on the approach.
- Security problems go through [SECURITY.md](SECURITY.md), not public issues.

## Set up

Requirements: CMake 3.21+, a C++17 compiler, Qt 6.4+ with Widgets, Svg, Network and Test.

```
# Debian / Ubuntu
sudo apt install cmake ninja-build qt6-base-dev qt6-svg-dev libgl1-mesa-dev

cmake -S . -B build -G Ninja
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
./build/lablee
```

Keep your Qt code compatible with Qt 6.4, the minimum in `CMakeLists.txt`. Guard newer APIs with `QT_VERSION_CHECK` (see `src/ui/Theme.cpp`).

## Where things live

| Path | What it holds |
|---|---|
| `src/core/` | `Annotation` (shapes and geometry), `Project` (folder state, canonical sidecar, load and save, dataset export, class operations), `Validator`, `FileUtil` (atomic writes), `ImageCache`, `ImageLoader`, `Thumbnails`, `JobRunner` |
| `src/formats/` | `Formats.cpp`: every reader and writer, the format table; `Rle.cpp`: COCO RLE decoding and mask to polygon |
| `src/aug/` | `Augment.cpp`: transform catalog, `applyStep`, dataset job |
| `src/ai/` | `ModelRunner.cpp`: teacher model profiles, local commands, remote HTTP, response parsing |
| `src/ui/` | `Canvas`, `MainWindow`, `Hotkeys`, `Theme`, `ModelsDialog`, `AugmentDialog` |
| `tests/` | `test_formats`, `test_consistency`, `test_rle`, `test_validate`, `test_scale`, `test_aug`, `test_models`, `test_ui` |

## Common changes

**Add a dataset format.** Add an entry to `allFormats()` in `src/formats/Formats.cpp`, write the writer and reader, list it in `defaultFormats()` if it should be a task default, add a case to the round-trip table in `tests/test_formats.cpp`, and update the format table in `README.md`.

**Add an augmentation.** Add an `AugSpec` to `augCatalog()`, add its branch to `applyStep()`, and add it to a preset if it belongs there. `tests/test_aug.cpp` already runs every catalog entry. If it moves pixels, add its id to the `geo` list in that test: the test checks that labels stay on the object for every shape type.

**Add an action or hotkey.** Create it with `makeAction()` in `MainWindow::buildActions()` with a unique id like `group.name`. Every action is automatically listed in the shortcuts dialog and gets a user override from settings.

**Add a validation check.** Add the check in `Validator.cpp` (`checkAnnotations` for geometry, `lintFile` for raw files), give it a stable code, mark whether it is auto-fixable, add the case to the deliberately broken dataset in `tests/test_validate.cpp`, and list it in the README table.

**Run something long.** Never block the UI thread. Wrap the work in `runJob()` on a copy of `Project` (it is cheap to copy), report progress through the callback, and honor its return value as cancellation.

**Change colors.** Tokens live in `Theme.cpp` and follow the styling guide. Check contrast for new pairs (4.5:1 for text, 3:1 for controls).

## Code style

- C++17, four spaces, about 120 columns, braces on the same line. Match the surrounding file.
- Namespace `lablee`. Keep `src/core`, `src/formats`, `src/aug` and `src/ai` free of widget code so they stay testable without a display.
- Prefer small functions and early returns. Comments explain why, not what.
- Do not use `near`, `far` or `min`/`max` as identifiers: they are macros in `windows.h`.
- No new dependencies without discussion. Qt is the only runtime dependency today.

## Tests

Every behavior change needs a test. The suite must pass headless:

```
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

`test_ui` drives the real window with simulated mouse events. Set `LABLEE_SHOT_DIR=/some/dir` to have it write screenshots of the themes and dialogs, which is how the README images are produced.

## Commits and pull requests

- One logical change per pull request, with a clear title and a short description of what and why.
- Imperative commit subjects: "Fix mosaic clipping", not "Fixed" or "Fixes".
- Update `CHANGELOG.md` under "Unreleased" for anything a user would notice.
- Add a screenshot for UI changes, in both light and dark themes.
- CI builds Linux, Windows and macOS. Please keep it green.

## UI changes

Lablee ships in light and dark. Every UI change has to work in both, and the UX audit enforces the basics:

- Colors come from `Theme` tokens. Never hard-code a color or set a widget style sheet; for colored text use a property, for example `label->setProperty("role", "warning")`.
- Size dialogs with `fitToScreen()` and let long forms scroll instead of forcing a tall window.
- Run `QT_QPA_PLATFORM=offscreen ./build/ux_audit` (it also runs in `ctest`). It fails on low contrast, invisible checkbox boxes, clipped widgets, missing focus indicators, and dialogs that do not fit. Add `LABLEE_SHOT_DIR=/tmp/ux` to write the renderings and look at them in both themes.
- Include light and dark screenshots in the pull request.

Process, labels, milestones and versioning are described in [docs/PLANNING.md](docs/PLANNING.md); the product roadmap is [docs/ROADMAP.md](docs/ROADMAP.md).

## Reporting bugs

Use the bug report form. Include your OS, how you installed Lablee (AppImage, zip, dmg or source), the task and format you were using, and steps to reproduce. For label problems, attach the smallest image and label file that shows it.
