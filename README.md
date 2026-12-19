# <img src="packaging/icon/harfang-splat-viewer-v4-1024.png" width="48" height="48" alt=""> HARFANG Splat Viewer

Open, inspect and reduce Gaussian splats in a single window. Compare two versions from the same camera and export the selected one. The viewer uses C++14, the installed HARFANG SDK, the classic Forward pipeline and Dear ImGui.

**Development version 0.3.0** · Tested on Apple Silicon with Metal. The [optimization specification](specifications/OPTIMIZATION.md) covers the new inspector and the HARFANG fork of GaussSimplify. The [Windows x64 port](specifications/WINDOWS.md) still needs native Direct3D 11 testing. The [development roadmap](specifications/ROADMAP.md) covers SPZ and SPLAT export, the Inno Setup installer and [live H.264 recording](specifications/LIVE_RECORDING.md).

![Houseplant reduced from 113,648 to 50,000 splats in the Metal viewport](specifications/screenshots/houseplant-reduced.png)

## Reduce your first capture

1. Launch the viewer to open *Houseplant* by Marcel Padilla. For your own capture, drop a file on the window or choose **File → Open…**. Supported inputs include HGS2, binary little-endian Gaussian PLY, headerless 32-byte SPLAT and gzip SPZ v2/v3 without extensions.
2. In **Optimize**, enter `50000` in **Max splats** or drag **Keep** to set a percentage. Zero keeps all available splats. Choose **GaussSimplify** for appearance-aware merging or **Uniform** for a fast subset. Each run starts from the original.
3. Leave **SH degree** unchanged to retain view-dependent color. Lower it to save more space. **Quantized** uses compact HGS2 storage with some precision loss. **Float32** keeps the decoded values at full precision.
4. Click **Optimize**. You can continue navigating or cancel the job. The result shows the actual splat count and the HGS2 size relative to the input file. Houseplant at 50,000 splats with quantized storage went from 1.87 MiB to 0.83 MiB in our test.
5. Press **C** to switch between **Original** and **Optimized** at the same viewpoint. You can edit settings and still inspect the last completed result.
6. Click **Export Optimized As…** or **Export Original As…**. Choose HGS2 to save the exact preview, or Gaussian PLY for float attributes and the antialiasing flag. Choose a new filename. The viewer verifies each export and protects existing files.

File operations use private temporary storage. Keep disk space available for the source snapshot, intermediate PLY and HGS2 files. If loading or optimization fails, the last valid capture and result stay available. The [format table](specifications/ROADMAP.md#file-formats-in-version-10) lists the supported variants.

## Controls

| Action | Control |
| --- | --- |
| Open a capture | Cmd+O on macOS or Ctrl+O on Windows |
| Compare original and optimized versions | C |
| Orbit | Drag with the left mouse button |
| Pan | Drag with the middle or right mouse button |
| Zoom | Scroll |
| Toggle camera inertia | I, the **Inertia** checkbox or **View → Inertia** |
| Fit the capture and keep the current orientation | F |
| Restore the initial orientation and framing | R |

**Inertia** starts enabled. Orbit and pan ease into a drag and coast briefly on release. The wheel moves smoothly towards the requested distance. Reverse the wheel to cancel pending travel. Turn inertia off for direct tracking and immediate stops. Framing, resetting the view and leaving the viewport clear any remaining motion.

Use **View → Inspector** to toggle the side panel. Change the background or opacity, or choose **Points (debug)** for a reduced preview. These display controls leave the file unchanged. Choose **File → Open Houseplant Sample** to return to the example.

## Build on macOS

Use CMake 3.26 or later, Ninja, a C++14 compiler and three matching HARFANG packages. The [SDK integration guide](specifications/INTEGRATION_SDK.md) explains how to prepare them independently. The default layout places the following directories next to this repository.

```text
harfang-splat-viewer/
install/
  cppsdk/          cmake/, include/, lib/, bin/
  assetc/          assetc, shaderc, gsplatc, gauss_simplify, OpenMP and licenses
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

The `viewer_assets` target stages the shader sources and project assets in `build/asset_input`, runs `assetc`, then copies the runtime files into the app. The `viewer_reducer` target stages the standalone GaussSimplify executable, OpenMP runtime and third-party notices. The installed bundle also includes the compiled shaders, font, sample and SDK runtime libraries. It runs independently of the SDK and the build directory.

**macOS release 0.2.0** · Apple accepted the arm64 build with the [blue owl eye icon](specifications/ICON.md) on December 19, 2026. The release archive is `harfang-splat-viewer-0.2.0-macos-arm64.zip`. Its app includes the notarization ticket. The commands above install development builds separately in `dist/dev` to preserve the signed release in `dist`. Rebuilding or changing the app requires a new signature and notarization for distribution.

## Build on Windows x64

Use Visual Studio 2022, CMake 3.26 or newer and the Windows DX11 versions of the three packages. See the [Windows build guide](specifications/WINDOWS.md) for SDK preparation, alternate paths and the native test checklist.

```powershell
cmake --workflow --preset windows-x64
cmake --install build/windows-x64 --config Release --component viewer
& ".\dist\windows-x64\harfang-splat-viewer.exe"
```

## Check a build or open a file from the terminal

`sdk_and_camera`, `navigation` and `optimization` run without a window. The optimization test launches the packaged reducer and checks cancellation, repeated runs, SH bands, source preservation and verified exports. The optional `forward_smoke` test exercises rendering, camera movement, resizing and the point preview. With GPU tests enabled, `installed_viewer` also runs a reduction from a relocated installation. Use `VIEWER_GPU_TESTS=OFF` on machines without a graphical session.

```sh
viewer="$PWD/dist/dev/HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer"
"$viewer" --smoke-reduce --screenshot "$PWD/build/houseplant-reduced"
"$viewer" "/path/to/capture.spz"
```

On Metal, the smoke command writes `build/houseplant-reduced.tga` after reducing the sample to 50,000 splats. Use `--smoke` for the unmodified capture.

See the [project license](LICENSE) and [Houseplant and Roboto credits](assets/NOTICE.txt). The bundled sample is rotated 180° around X and encoded as quantized HGS2 at build time. Direct imports preserve the source axes. The packaged `licenses` folder includes the GaussSimplify and dependency notices.
