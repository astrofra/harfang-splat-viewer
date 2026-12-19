# <img src="packaging/icon/harfang-splat-viewer-v4-1024.png" width="48" height="48" alt=""> HARFANG Splat Viewer

Open a native HARFANG Gaussian splat capture (`.hgs`, HGS2) and inspect it in a single window. The viewer uses C++14, the installed HARFANG SDK, the classic Forward pipeline, and Dear ImGui.

**Version 0.2.0** · Tested on macOS with Apple Silicon and Metal. The [Windows x64 port](specifications/WINDOWS.md) is ready for native build and Direct3D 11 testing. The [live H.264 recording specification](specifications/LIVE_RECORDING.md) describes the planned FFmpeg integration. Direct PLY, SPLAT and SPZ import, optimization, export and the Inno Setup installer are on the [development roadmap](specifications/ROADMAP.md).

![Houseplant in the Metal viewport with capture statistics and display controls](specifications/screenshots/houseplant.png)

## Try it

Launch the application to see *Houseplant* by Marcel Padilla. Drop an HGS2 file into the window or choose **File → Open…**. If the file fails validation, the current capture stays open. Use **File → Open Houseplant Sample** to return to the example.

| Action | Control |
| --- | --- |
| Open an HGS2 file | Cmd+O on macOS or Ctrl+O on Windows |
| Orbit | Drag with the left mouse button |
| Pan | Drag with the middle or right mouse button |
| Zoom | Scroll |
| Toggle camera inertia | I, the **Inertia** checkbox or **View → Inertia** |
| Fit the capture and keep the current orientation | F |
| Restore the initial orientation and framing | R |

**Inertia** starts enabled. Orbit and pan ease into a drag and coast briefly on release. The wheel moves smoothly towards the requested distance. Reverse the wheel to cancel pending travel. Turn inertia off for direct tracking and immediate stops. Framing, resetting the view and leaving the viewport clear any remaining motion.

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
cmake --install build --prefix "$PWD/dist/dev" --config Release --component viewer
open "dist/dev/HARFANG Splat Viewer.app"
```

The `viewer_assets` target stages the shader sources and project assets in `build/asset_input`, runs `assetc`, then copies the runtime files into the app. The installed bundle includes the compiled shaders, font, sample, and SDK runtime libraries. It runs independently of the SDK and the build directory.

**macOS release 0.2.0** · Apple accepted the arm64 build with the [blue owl eye icon](specifications/ICON.md) on December 19, 2026. The release archive is `harfang-splat-viewer-0.2.0-macos-arm64.zip`. Its app includes the notarization ticket. The commands above install development builds separately in `dist/dev` to preserve the signed release in `dist`. Rebuilding or changing the app requires a new signature and notarization for distribution.

## Build on Windows x64

Use Visual Studio 2022, CMake 3.26 or newer and the Windows DX11 versions of the three packages. See the [Windows build guide](specifications/WINDOWS.md) for SDK preparation, alternate paths and the native test checklist.

```powershell
cmake --workflow --preset windows-x64
cmake --install build/windows-x64 --config Release --component viewer
& ".\dist\windows-x64\harfang-splat-viewer.exe"
```

## Check a build or open a file from the terminal

`sdk_and_camera` and `navigation` run without a window. The latter checks the C++ camera against reference samples from the Saari Lua controllers. The optional `forward_smoke` test renders Houseplant, exercises the camera, resizes the window and switches to the point preview and back. The `installed_viewer` test checks a relocated install and runs it from a different directory. Set `VIEWER_GPU_TESTS=OFF` on machines without a graphical session.

```sh
viewer="$PWD/dist/dev/HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer"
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
