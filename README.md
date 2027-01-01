<div align="center">

English | **[简体中文](README.zh-CN.md)**

</div>

# simple-image-filter · Lightweight Image Editor

A lightweight Qt-based desktop image editor: adjustments, filters, cropping, resizing, rotation & flip, before/after comparison, and multi-format export.

> v2.0 UI redesign: persistent toolbar + three-column workspace + right-side inspector panel, replacing the old hidden right-click menu and auto-fading floating bar.

## Features

- **Basic adjustments**: brightness, contrast, saturation, color temperature, opacity — live preview, double-click a slider to reset, histogram reference
- **Filter presets**: 43 filters (44 items with "Original"), 7 categories, with sample thumbnails, category filtering and intensity control
  - **Document scan**: Enhanced Scan, B&W Scan (removes shadows and color cast, paper whitened, text darkened; B&W uses adaptive binarization)
  - **Portrait**: Japanese clear, creamy skin, cool white skin, soft-focus skin smoothing
  - **Landscape**: teal & orange, HDR clarity, dehaze (dark channel prior), low-key mood, sunset gold
  - **Styles**: warm sun film, cool sea breeze, old photo, retro HK film, Film · Portra / Classic Chrome, light-leak old photo, neon cyberpunk, double exposure, cinematic 709, vivid, soft, sepia nostalgia, film grain
  - **Optical simulation**: polarizer (CPL), ND filter, graduated ND (GND), black pro-mist, white pro-mist, star filter, macro shallow depth of field
  - **Effects**: metallic, invert, Laplacian sharpen, Sobel edges, edge outline, binarize, hue rotate, emboss
  - **B&W**: classic black & white, soft gray B&W, high-contrast B&W
- **Crop & resize**: "Crop" (frame your composition) and "Resize" (enter pixel width/height inline in the crop tab, no popup) are clearly separated
- **AI super resolution** (crop tab): built-in Real-ESRGAN general-x4v3 small model, local CPU tiled inference, 2× / 4×; disabled with a hint when output would exceed limits, cancellable, one-step undo
- **Local edit** (left "Local" tab):
  - **Selective adjustment**: brush / linear gradient / radial gradient masks with feathering, mask invert and eraser; effects include blur, mosaic, brighten, darken, boost/desaturate, warm, cool, sharpen, local B&W — live preview, single-step undo
  - **Remove & heal**: paint a mask and auto-heal; three modes — **AI Object Removal** (built-in MI-GAN 512 model, local CPU tiled inpainting of surrounding content; default mode, good for larger objects, passers-by, plain backgrounds; progress + cancel), **Spot Heal** (smooth diffusion, good for small blemishes) and **Content-Aware Fill** (search & copy from surrounding texture, good for objects and watermarks)
  - **Document perspective correction**: drag four corners onto the paper edges for four-point perspective rectification; "Auto detect borders" (built-in DocAligner small model, offline local inference) then fine-tune by dragging; can be combined with Enhanced / B&W Scan
- **Annotation & doodle** (left "Annotate" tab, 10 tools):
  - **Tools**: select, pen, highlighter (translucent marker, auto yellow), eraser (erases strokes and splits at breaks; touching shapes/arrows/text deletes the whole object), line, arrow, rectangle, rounded rectangle, ellipse, text
  - **Styles**: 10-swatch palette + custom color picker; width 1–20 px (highlighter defaults to 14 px, eraser 12–80 px); shapes support outline / filled / outline + fill; text supports font size 14–72 px, bold, translucent plate, multi-line input
  - **Editing**: click to select with the select tool, drag to move, drag corner handles to resize, click the red × or press `Delete` to remove, double-click text to edit, list select/delete/clear all; 100-step object-level undo/redo
  - **Flatten**: "Flatten to image" burns annotations into the picture as one undo step; switching tabs or exporting auto-flattens uncommitted annotations
- **View**: checkerboard transparency, anchor zoom, fit window, 100%, hold `Space` or click "Compare original" for split comparison
- **Editing safety**: 50-step undo/redo, result arbitration before display (only the latest computation shows), close confirmation for unsaved changes
- **Import/export**: open / drag-drop / paste images; export PNG / JPG / WebP with quality and alpha options

## Keyboard shortcuts

| Action | Shortcut | Action | Shortcut |
|---|---|---|---|
| Open image | `Ctrl+O` | Paste image | `Ctrl+V` |
| Undo / redo | `Ctrl+Z` / `Ctrl+Shift+Z` (or `Ctrl+Y`) | Restore original | `Ctrl+E` |
| Export image | `Ctrl+S` | Zoom in / out | `Ctrl+=` / `Ctrl+-` |
| Fit window / 100% | `Ctrl+0` / `Ctrl+1` | Rotate left / right 90° | `Ctrl+←` / `Ctrl+→` |
| Hold to compare | `Space` | Shortcut help | `F1` |

Annotation mode has its own tool shortcuts (active when the annotation canvas has focus): `V` select, `B` pen, `H` highlighter, `E` eraser, `L` line, `A` arrow, `R` rectangle, `O` ellipse, `T` text, `Delete` remove selected, `Esc` deselect, `Ctrl+Z` / `Ctrl+Shift+Z` undo/redo annotation objects.

Shortcuts are maintained in a single source of truth, `src/core/shortcuts.h`; the help panel and bindings always match.

## Build

Requires Qt 5.12+ or Qt 6 with the `core gui widgets concurrent` modules (no DTK, no QtSvg), a C++17 compiler and CMake (to build the ncnn static library); OpenMP is optional.

```bash
# Build the local inference runtime ncnn static library first (output in build-ncnn/)
bash scripts/build-ncnn.sh

# Then build the app
mkdir build && cd build
qmake ../simple-image-filter-process.pro VERSION=2.1.0
make -j4
```

On Windows (MinGW) run `bash scripts/build-ncnn.sh` in Git Bash as well (make sure `cmake` and MinGW `gcc/g++` are on PATH); ncnn automatically builds with OpenMP. On Linux it defaults to simpleomp, so no `libgomp` dependency is introduced.

Optional qmake flags:

| Flag | Description |
|---|---|
| `VERSION=2.1.0` | Version string embedded in the app (default `2.1.0`) |
| `CONFIG+=use_dtk` | Enable DTK on systems providing `dtkwidget` (off by default) |
| `CONFIG+=no_openmp` | Disable OpenMP (old toolchains / minimal builds) |
| `CONFIG+=static_libstdcpp` | Statically link libstdc++/libgcc (compatibility with old distros) |

## Unit tests

Coverage includes the undo stack, filter pipeline & async arbitration, shortcut single source of truth, crop geometry, image import/export, canvas, crop canvas/dialog, inspector panel, dialogs, annotation model & rendering, annotation canvas interaction, DocAligner post-processing/model inference/perspective dialog prefill, AI super resolution (model resources/tile consistency/cancel/alpha/panel widgets), MI-GAN object removal (model resources/mask bounding box/inpainting/soft-mask binarization/hallucination regression/cancel/limits/dialog interaction) and the main window end-to-end flow — **15 test suites / 130 cases** in total.

```bash
bash scripts/build-ncnn.sh
mkdir build-tests && cd build-tests
qmake ../tests/tests.pro
make -j4
QT_QPA_PLATFORM=offscreen ./unit_tests
```

## Continuous integration & release (GitHub Actions)

The repository is mirrored from Gitee to GitHub (`dependon/simple-image-filter`).

- `.github/workflows/ci-build.yml`: on pushes to `master`, PRs or version tags, builds the ncnn static library first, then compiles and runs all 130 unit tests on Linux (Qt 5.15, no DTK) and Windows (Qt 6.8.3 MinGW).
- `.github/workflows/release.yml`: on version tags (`2.1.0` or `v2.1.0`), builds all installer types and creates the GitHub Release; you can also run the `Release` workflow manually from the Actions page with a version number.

| Artifact | Build environment | Notes |
|---|---|---|
| `simple-image-filter_<version>_amd64.deb` | Ubuntu 22.04 + Qt 5.15 | Packaged with `dpkg-buildpackage`; desktop file, icon, man page and translations included |
| `simple-image-filter-<version>-x86_64.AppImage` | `manylinux2014` (CentOS 7 baseline, glibc 2.17+) container | Bundles Qt and dependencies; universal Linux portable package |
| `simple-image-filter-<version>-1.el7.x86_64.rpm` | Same container | CentOS 7 / RHEL 7 installer, statically linked libstdc++ |
| `simple-image-filter-<version>-windows-x64.zip` | Windows + Qt 6.8.3 MinGW | Portable zip (`windeployqt`) |
| `simple-image-filter-<version>-windows-x64-setup.exe` | Same | NSIS installer |

Release steps:

```bash
# Tag locally and push; Gitee mirrors to GitHub and triggers the Release workflow
git tag v2.1.0
git push origin master --tags
```

If the Gitee mirror hasn't synced the tag, run the `Release` workflow manually on GitHub Actions with `version=2.1.0`.

### Local packaging scripts

```bash
# 1) Debian / Ubuntu .deb (on a Debian/Ubuntu host; needs qtbase5-dev, qt5-qmake, qttools5-dev-tools, debhelper, fakeroot)
dpkg-buildpackage -us -uc -b

# 2) AppImage: generate the AppDir in a CentOS 7 / manylinux2014 container, then pack on the host
docker run --rm -v "$PWD":/workspace -w /workspace quay.io/pypa/manylinux2014_x86_64:latest \
  bash /workspace/.ci/manylinux-build.sh appimage
VERSION=2.1.0 bash packaging/appimage/pack-appimage.sh

# 3) CentOS 7 RPM (inside a CentOS 7 / manylinux2014 container)
docker run --rm -v "$PWD":/workspace -w /workspace quay.io/pypa/manylinux2014_x86_64:latest \
  bash /workspace/.ci/manylinux-build.sh rpm

# 4) Windows: collect Qt runtime with windeployqt, then build the zip / NSIS installer
```

## Project layout

```
src/
  main.cpp                 App entry point (version string, translation paths)
  application.h/.cpp       Application object
  core/                    Undo stack, async filter pipeline, crop geometry, local edit (masks/heal/perspective), annotation (object model/rendering/eraser), AI model resources, DocAligner, AI super resolution (SuperRes), MI-GAN object removal (MiganInpaint), import/export, shortcut constants
  models/                  Bundled ncnn models (DocAligner lcnet100, Apache-2.0; Real-ESRGAN general-x4v3, BSD-3-Clause; MI-GAN 512, MIT / Places2 data terms — see THIRD_PARTY_NOTICES)
  ui/                      Main window, tool rail, canvas, inspector panel, dialogs, design tokens & icons
  api/imageapi.cpp         Legacy filter algorithms (kept)
  install/                 Desktop entry file
  icon/                    App icons (original / 256px / ico)
tests/                     QtTest unit tests (15 suites / 130 cases)
third_party/ncnn/          ncnn 20261020 sources (BSD-3-Clause; static library built by scripts/build-ncnn.sh)
tools/ai/                  AI model conversion scripts & docs (DocAligner ONNX rewriting, Real-ESRGAN conversion notes, etc.)
scripts/                   ncnn build script
.ci/                       manylinux2014 container build entry (used by the Release workflow)
packaging/
  appimage/                AppDir build & AppImage packing scripts
  rpm/                     RPM spec & CentOS 7 build script
  windows/                 NSIS installer script
debian/                    Debian / Ubuntu packaging configuration
.github/workflows/         CI & Release workflows
```

## License

This project is released under the MIT license (see the root `LICENSE`); third-party components (ncnn BSD-3-Clause, DocAligner model Apache-2.0, Real-ESRGAN model BSD-3-Clause, MI-GAN 512 model MIT / Places2 data terms notice) are listed in `THIRD_PARTY_NOTICES.md`.

MIT · Copyright (c) 2020-2027 LiuMingHang
