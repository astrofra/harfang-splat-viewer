# Splat Workbench guide

## Render from the command line

After a [macOS build](#build-on-macos), run the executable inside the app bundle. These commands create two new output directories beside the example files.

```sh
viewer="$PWD/dist/dev/Splat Workbench.app/Contents/MacOS/Splat Workbench"
"$viewer" --render examples/inspect.json
"$viewer" --render examples/motion.json
```

The [inspection example](../examples/inspect.json) saves five PNGs of Houseplant in `examples/inspection/`. The [motion example](../examples/motion.json) creates a four-second MP4 and a three-frame depth sequence in `examples/motion/`. **Only video needs FFmpeg** with libx264 on `PATH` or an absolute executable path in `VIEWER_FFMPEG`. A hidden GPU window requires a working graphics session. The renderer excludes all UI and uses the exact requested pixel dimensions.

To inspect your own file, edit `input` and use a fresh `output_dir` under an existing parent. Paths in a job file resolve relative to that file. For a terminal or a [Codex session](CODEX_SNAPSHOTS.md), pass JSON on standard input and use paths relative to the working directory.

```sh
mkdir -p out
"$viewer" --render - <<'JSON'
{
  "input": "@houseplant",
  "output_dir": "out/inspection-01",
  "width": 960, "height": 720,
  "camera": {"yaw": 25, "pitch": 10},
  "shots": [
    {"name": "color"},
    {"name": "depth", "mode": "depth"},
    {"name": "energy", "mode": "sh"}
  ]
}
JSON
```

The command returns a JSON result with absolute file paths. Open `manifest.json` for each frame's camera, visible bounds, time and foreground count. Null bounds flag a potentially blank view. Reuse the eye, target, FOV and clip range to reproduce a snapshot. See the [render job specification](RENDER_JOBS.md) for all modes, camera paths and error handling.

**Diagnostics** are also available under **Inspector → Display**. Depth runs from yellow (near) to violet (far). SH energy highlights strong directional color coefficients. Projected size highlights large screen footprints. Compare **Base color (SH0)** with full color to see the contribution of the higher bands at the current angle.

| Full color | Center depth | Projected size |
| --- | --- | --- |
| ![Houseplant in color](screenshots/plant-color.png) | ![Depth of the same view](screenshots/plant-depth.png) | ![Projected Gaussian size in the same view](screenshots/plant-size.png) |

## Train a capture

For automation, see [Training jobs for AI agents](../documentation/Splat-Workbench.md#training-jobs). The CLI also accepts plain image sequences and can reserve validation views, export a spherical background and measure quality.

1. Choose **File → Create Gaussian Splat…**. Full builds on Apple Silicon and Windows include the training engine. To use a different executable, expand **Training engine** and choose **Locate OpenSplat…**, or set `VIEWER_OPENSPLAT` to an absolute path before launch.
2. Select the **Project folder** containing a COLMAP, Nerfstudio, OpenSfM or OpenMVG reconstruction. COLMAP text and binary models are supported at the root, in `sparse/` or in `sparse/0/`. Select the parent of `images/`. Photographs alone require a separate reconstruction step. For a folder with multiple formats, select the layout to use.
3. Use **Save PLY as…** to choose a new file outside the project. Check the image and point counts. The viewer trains on a temporary working copy of the reconstruction. It removes the copy after training and leaves the source images and camera files unchanged.
4. Choose **Quick check** for 2,000 iterations at half resolution and SH1, or **Defaults** for 30,000 iterations at original resolution and SH3. **Auto** lets OpenSplat select CUDA or MPS when available. Check the backend in the progress panel. **CPU** forces a slower CPU run. If memory runs out, increase **Image downscale** or lower **Gaussian budget**.
5. Press **Start Training**. Keep navigating the current scene, open **Details** for the trainer log or choose **Cancel**. The application waits for a successful exit, verifies the PLY and builds a float preview before saving. Existing files are protected. If saving fails, use **Save As…** to retain verified output. Files above the import limits can only be saved unverified.

The new capture opens as **Original**. With COLMAP and the original coordinates, **View → First training camera** recalls the first camera position, orientation and vertical field of view. The interactive camera accounts for COLMAP's image axes. It assumes a centered, undistorted lens and adapts to the window aspect ratio. **Frame All** includes distant splats, including sky and reflection artifacts. **Reset View** restores the standard viewer camera. **Center and rescale** changes the saved coordinates and disables this camera shortcut. The original OpenSplat PLY keeps its iteration comment. Use a new filename for derivatives.

To reopen the PLY from the first camera, supply the original project folder explicitly. This reads the reconstruction without running OpenSplat. A plain file open still fits the entire capture. JSON render jobs keep the original viewer camera conventions.

```powershell
& ".\splat-workbench.exe" "D:\results\island.ply" --colmap-view "D:\captures\island"
```

See [OpenSplat integration](OPENSPLAT.md) for accepted files, import budgets and recovery behavior.

## Reduce your first capture

1. Launch the viewer to open *Houseplant* by Marcel Padilla. For your own capture, drop a file on the window or choose **File → Open…**. Supported inputs include HGS2, binary little-endian Gaussian PLY, headerless 32-byte SPLAT and gzip SPZ v2/v3 without extensions.
2. In **Optimize**, enter `50000` in **Max splats** or drag **Keep** to set a percentage. Zero keeps all available splats. Choose **GaussSimplify** for appearance-aware merging or **Uniform** for a fast subset. Each run starts from the original.
3. Leave **SH degree** unchanged to retain view-dependent color. Lower it to save more space. **Quantized** uses compact HGS2 storage with some precision loss. **Float32** keeps the decoded values at full precision.
4. Click **Optimize**. You can continue navigating or cancel the job. The result shows the actual splat count and the HGS2 size relative to the input file. Houseplant at 50,000 splats with quantized storage went from 1.87 MiB to 0.83 MiB in our test.
5. Press **C** to switch between **Original** and **Optimized** at the same viewpoint. You can edit settings and still inspect the last completed result.
6. Click **Export Optimized As…** or **Export Original As…**. Choose HGS2 to save the exact preview, or Gaussian PLY for float attributes and the antialiasing flag. Choose a new filename. The viewer verifies each export and protects existing files.

File operations use temporary storage. Keep disk space available for the source snapshot, intermediate PLY and HGS2 files. If loading or optimization fails, the last valid capture and result stay available. The [format table](ROADMAP.md#file-formats-in-version-10) lists the supported variants.

## Controls

| Action | Control |
| --- | --- |
| Open a capture | Cmd+O on macOS or Ctrl+O on Windows |
| Compare original and optimized versions | C |
| Switch between orbit and flight | V, the **Fly** button or **View → Fly** |
| Orbit | Drag with the left mouse button |
| Choose free rotation or a fixed vertical axis | Orbit selector in the toolbar or **View → Orbit mode** |
| Pan | Drag with the middle or right mouse button |
| Zoom | Scroll |
| Toggle camera inertia | I, the **Inertia** checkbox or **View → Inertia** |
| Fit the capture and keep the current orientation | F |
| Restore the initial orientation and framing | R or double-click with the left mouse button in the 3D view |

**Trackball** is the default. It allows free rotation, including roll. Move the pointer near the circumference of the virtual sphere to reveal the blue guide. The circle stays visible during rotation. Its diameter is 80% of the shorter side of the 3D view.

Choose **Turntable (Y up)** or **Turntable (Z up)** to keep the horizon level. Drag horizontally to orbit the selected world axis and vertically to change elevation. The camera stops just short of each pole. Switching modes keeps the pivot and distance. The selector is also available under **View → Orbit mode** in narrow windows.

Start a drag inside the 3D view to orbit, pan or look around in Fly. Drag up to rotate the front of the subject upward, pan up or look up in Fly. The pointer disappears while you drag, so you can keep moving past the edge of the window or screen. Release the mouse button or press **Esc** to restore the pointer at the starting position. Switching to another application also releases the pointer.

**Inertia** starts enabled. Orbit and pan ease into a drag and coast briefly on release. The wheel moves smoothly towards the requested distance. Reverse the wheel to cancel pending travel. Turn inertia off for direct tracking and immediate stops. Framing, resetting the view and losing window focus clear any remaining motion.

Use **View → Inspector** to toggle the side panel. Change the background or opacity, or choose **Points (debug)** for a reduced preview. These display controls leave the file unchanged. Choose **File → Open Houseplant Sample** to return to the example.

### Fly through a capture

Press **V** to enter Fly. Drag with the left or right mouse button in the 3D view to look around. Forward follows your gaze, including when you look up or down. Movement keys keep working over the toolbar and outside the window while Splat Workbench has focus and no control is using the keyboard.

With **Inertia** on, the camera accelerates smoothly and glides briefly after you release the keys. You can look around during the glide without changing course. Turns ease to a stop more quickly than movement. Press **I** to cancel any remaining motion and switch to direct control. Press **I** again to restore smoothing. Orbit and Fly share this setting.

| Action | AZERTY | QWERTY | Alternative |
| --- | --- | --- | --- |
| Forward / back | Z / S | W / S | ↑ / ↓ |
| Left / right | Q / D | A / D | ← / → |
| Rise / descend | Space / X | Space / X | |
| Fly four times faster | Hold Shift | Hold Shift | |

Scroll up to increase speed or down for fine adjustments. The initial speed scales with the distance to the orbit pivot, so you can zoom in before entering Fly for a slower start. **Inspector → Camera controls** shows the key names for your keyboard layout.

**Reset View** or **R** restores the starting view and stops the camera. You stay in Fly with the same speed setting and can move forward immediately. Press **V** to resume orbiting from the current viewpoint. **F** frames the capture and **View → First training camera** recalls the calibrated view when available. Both return to orbit mode.

## Build on macOS

Use CMake 3.26 or later, Ninja, a C++14 compiler and three matching HARFANG packages. The [SDK integration guide](INTEGRATION_SDK.md) explains how to prepare them independently. The default layout places the following directories next to this repository.

```text
splat-workbench/
install/
  cppsdk/          cmake/, include/, lib/, bin/
  assetc/          assetc, shaderc, gsplatc, gauss_simplify, OpenMP and licenses
  core-package/    core/gaussian_splatting/ and core/shader/
```

For a clean Release build, run [rebuild.sh](../rebuild.sh) from the viewer repository.

```sh
./rebuild.sh
open "dist/dev/Splat Workbench.app"
```

The script uses the installed SDK, compiles the assets, runs CTest and replaces the development app only after a successful install. Each run uses a fresh directory under `build/`. A failed run keeps that directory for troubleshooting. Use `./rebuild.sh --no-gpu` without a graphical session. Set `HG_DIST` to change the distribution root or use `HG_CPPSDK_PATH`, `HG_ASSETC_PATH` and `HG_CORE_PACKAGE_PATH` for separate locations.

For incremental development, use CMake directly. Pass `-DHG_DIST=/path/to/install` on the first command to select another SDK distribution.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVIEWER_GPU_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$PWD/dist/dev" --config Release --component viewer
open "dist/dev/Splat Workbench.app"
```

The `viewer_assets` target stages the shader sources and project assets in `build/asset_input`, runs `assetc`, then copies the runtime files into the app. The `viewer_reducer` target stages the standalone GaussSimplify executable, OpenMP runtime and third-party notices. The installed bundle also includes the compiled shaders, font, sample and SDK runtime libraries. It runs independently of the SDK and the build directory.

### Full build on Apple Silicon

Use a native arm64 shell on macOS 14 or newer with the three matching HARFANG packages above, Git, Python 3, CMake 3.26+, Ninja and Xcode. Select Xcode as the developer directory. Check `xcrun -sdk macosx metal --version`. If Xcode reports that the Metal toolchain is missing, install it with `xcodebuild -downloadComponent MetalToolchain`.

```sh
./rebuild.sh --full
open "dist/dev/Splat Workbench.app"
```

This builds the app from scratch and replaces the development copy after the tests pass. The first run downloads OpenSplat, LibTorch and OpenCV. Subsequent runs reuse verified archives in `build/downloads/`. Set `VIEWER_OPENSPLAT_JOBS` to adjust the parallel compiler jobs (default 3). For a machine without a graphical session, `./rebuild.sh --full --no-gpu` compiles the Metal kernels and exercises training on CPU. Keep using `./rebuild.sh` for the lightweight build.

For incremental builds, use the preset instead. Run from the viewer repository.

```sh
cmake --workflow --preset macos-arm64-full
cmake --install build/macos-arm64-full --component viewer
```

**File → Create Gaussian Splat…** should show the included engine. Leave **Device** on **Auto** and check for **MPS** in the progress panel. The [installation test](../cmake/CheckInstalled.cmake) relocates the app, checks the worker signature, trains on a tiny synthetic reconstruction and checks the resulting PLY. With GPU tests enabled, it also requires the worker to load its bundled Metal library on MPS. To check discovery and command-line compatibility without training, run

```sh
env -u VIEWER_OPENSPLAT "dist/dev/Splat Workbench.app/Contents/MacOS/Splat Workbench" --check-bundled-trainer
```

## Notarize a macOS release

[notarize.sh](../notarize.sh) works on a copy of the app in `dist/dev/`. It requires Xcode's command-line tools, a Developer ID Application certificate with its private key and a `notarytool` Keychain profile. It selects the only valid Developer ID Application identity and defaults to the existing `martian-melodies-notary` profile. Set `IDENTITY` to the full certificate name when several are available, or `NOTARY_PROFILE` to use another profile.

```sh
./notarize.sh --check
```

This optional check queries Apple to verify access, signs a temporary copy without a timestamp and tests the extracted ZIP. It leaves the development and release apps unchanged. To submit the build to Apple, run the script without arguments.

```sh
./notarize.sh
```

For full builds the script signs OpenSplat’s libraries and helper bundle before signing the viewer. It repeats the worker probe on the extracted ZIP. The script [signs the nested code and app](https://developer.apple.com/documentation/xcode/creating-distribution-signed-code-for-the-mac) with Hardened Runtime and secure timestamps. After [Apple accepts the submission](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow), it staples the ticket to the app, creates a new ZIP and checks the extracted app with Gatekeeper. By default it also runs the Houseplant reduction test. Set `VIEWER_GPU_TESTS=OFF` for a headless launch check.

The verified app, versioned ZIP and SHA-256 checksum go in `dist/`. The signed submission, Apple log and any replaced release files stay under `build/notarization/<submission-id>/`. If waiting is interrupted, keep that directory and run `./notarize.sh --resume <submission-id>` with the ID printed by the script. This reuses the signed copy without another upload.

**macOS release 0.2.0** · Apple accepted the arm64 build with the [blue owl eye icon](ICON.md) on December 19, 2026. The release archive is `harfang-splat-viewer-0.2.0-macos-arm64.zip`. Its app includes the notarization ticket.

## Build on Windows x64

Use Visual Studio 2022, CMake 3.26 or newer and the Windows DX11 versions of the three packages. See the [Windows build guide](WINDOWS.md) for SDK preparation, alternate paths and the native test checklist.

```powershell
cmake --workflow --preset windows-x64
cmake --install build/windows-x64 --config Release --component viewer
& ".\dist\windows-x64\splat-workbench.exe"
```

## Check a build or open a file from the terminal

`sdk_and_camera`, `navigation` and `optimization` run without a window. The optimization test launches the packaged reducer and checks cancellation, repeated runs, SH bands, source preservation and verified exports. The optional `forward_smoke` test exercises rendering, camera movement, resizing and the point preview. With GPU tests enabled, `installed_viewer` also runs a reduction from a relocated installation. With Python 3 installed, `render_jobs` also checks JSON validation. GPU-enabled tests check snapshot replay, diagnostic views, image sequences and encoder failures. If FFmpeg with libx264 and ffprobe are on `PATH`, they verify and decode an MP4. Use `VIEWER_GPU_TESTS=OFF` on machines without a graphical session.

```sh
viewer="$PWD/dist/dev/Splat Workbench.app/Contents/MacOS/Splat Workbench"
"$viewer" --smoke-reduce --screenshot "$PWD/build/houseplant-reduced"
"$viewer" "/path/to/capture.spz"
```

On Metal, the smoke command captures the complete UI in `build/houseplant-reduced.tga` after reducing the sample to 50,000 splats. Use `--smoke` for the unmodified capture.

See the [project license](../LICENSE) and [Houseplant and Roboto credits](../assets/NOTICE.txt). The bundled sample is rotated 180° around X and encoded as quantized HGS2 at build time. Direct imports preserve the source axes. The packaged `licenses` folder includes the GaussSimplify and dependency notices.
