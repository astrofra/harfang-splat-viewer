# HARFANG Splat Viewer

Open a native HARFANG Gaussian splat capture (`.hgs`, HGS2) and inspect it in a single window. The viewer uses C++14, the installed HARFANG SDK, the classic Forward pipeline, and Dear ImGui.

**First implementation milestone (M0–M1)** · Tested on macOS with Apple Silicon and Metal. The Windows Direct3D 11 configuration still needs testing. Direct PLY, SPLAT, and SPZ import, optimization, export, and the Inno Setup installer are on the [development roadmap](specifications/ROADMAP.md).

![Houseplant in the Metal viewport with capture statistics and display controls](specifications/screenshots/houseplant.png)

## Try it

Launch the application to see *Houseplant* by Marcel Padilla. Drop an HGS2 file into the window or choose **File → Open…**. If the file fails validation, the current capture stays open. Use **File → Open Houseplant Sample** to return to the example.

| Action | Control |
| --- | --- |
| Open an HGS2 file | Cmd+O on macOS or Ctrl+O on Windows |
| Orbit | Drag with the left mouse button |
| Pan | Drag with the middle or right mouse button |
| Zoom | Scroll |
| Fit the capture and keep the current orientation | F |
| Restore the initial orientation and framing | R |

Use **View → Inspector** to toggle the side panel. Change the background or opacity, or choose **Points (debug)** for a reduced preview. These display controls leave the file unchanged. Loading is synchronous in this version. Keep the file accessible while it is open because HARFANG can read it again when switching display modes.

## Build on macOS

Use CMake 3.26 or later, Ninja, a C++14 compiler and three matching HARFANG packages. The [SDK integration guide](specifications/INTEGRATION_SDK.md) explains how to prepare them independently. The default layout places the following directories next to this repository.

```text
harfang-splat-viewer/
install/
  cppsdk/          cmake/, include/, lib/, bin/
  assetc/          assetc and toolchains/ including shaderc and gsplatc
  core-package/    core/gaussian_splatting/ and core/shader/
```

Run these commands from the viewer repository. Set `-DHG_DIST=/path/to/install` on the first command for another distribution root. To use separate locations, set `HG_CPPSDK_PATH`, `HG_ASSETC_PATH` (the executable), and `HG_CORE_PACKAGE_PATH` (the directory containing `core/`).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVIEWER_GPU_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$PWD/dist" --config Release --component viewer
open "dist/HARFANG Splat Viewer.app"
```

The `viewer_assets` target stages the shader sources and project assets in `build/asset_input`, runs `assetc`, then copies the runtime files into the app. The installed bundle includes the compiled shaders, font, sample, and SDK runtime libraries. It runs independently of the SDK and the build directory.

## Check a build or open a file from the terminal

`sdk_and_camera` runs without a window. The optional `forward_smoke` test opens a real window, submits the sample to the GPU, exercises the camera, resizes the window, switches to the point preview and back, and exits. Leave `VIEWER_GPU_TESTS` off on machines without a graphical session.

```sh
viewer="$PWD/dist/HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer"
"$viewer" --smoke --screenshot "$PWD/build/houseplant"
"$viewer" "/path/to/capture.hgs"
```

On Metal, the first command writes `build/houseplant.tga`. To inspect a source capture before direct import is available, use the matching `gsplatc` tool. This Apple Silicon example keeps all splats and writes a new HGS2 file in a temporary directory.

```sh
tools="$PWD/../install/assetc/toolchains/host-darwin-arm64-target-darwin-arm64"
work="$(mktemp -d)"
"$tools/gsplatc" "/path/to/capture.ply" "$work/capture.hgs" --storage float32
"$viewer" "$work/capture.hgs"
```

To try the HARFANG fork of GaussSimplify from the same terminal, run the following example with the bundled sample. After opening the result, the inspector should report 50,000 splats from a source of 113,648. This reduction runs outside the viewer.

```sh
"$tools/gsplatc" assets/samples/plant.splat "$work/plant-50000.hgs" \
  --storage float32 --pre-rotate 180,0,0 --max-count 50000 \
  --gauss-simplify "$tools/gauss_simplify"
"$viewer" "$work/plant-50000.hgs"
```

See the [project license](LICENSE) and [Houseplant and Roboto credits](assets/NOTICE.txt). The sample is rotated 180° around X and encoded as quantized HGS2 at build time.
