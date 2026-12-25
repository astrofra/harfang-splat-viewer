# Splat Workbench

Splat Workbench uses HARFANG 3D to [view and optimize](specifications/GUIDE.md) 3D Gaussian splats in HGS2, PLY, SPLAT or SPZ format. Compare the original and optimized versions from the same viewpoint, then export to HGS2 or PLY. [JSON render jobs](specifications/RENDER_JOBS.md) automate PNG snapshots, image sequences and H.264 video.

**Version 1.0.0 uses [right/down/forward axes](documentation/Splat-Workbench.md#gaussian-ply-coordinates)** for Gaussian PLY import and export. Use the original project cameras for rendering. Existing PLY files saved in a Y-up project frame need conversion or retraining. Build with the HARFANG 3.5.0 C++ SDK or a compatible later release and the matching `gsplatc`.

![Splat Workbench showing the optimized Houseplant model and the reduction settings](specifications/screenshots/houseplant-reduced.png)

*[Houseplant by Marcel Padilla](assets/NOTICE.txt), reduced from 113,648 to 50,000 splats.*

Press **V** to [fly through a capture](specifications/GUIDE.md#fly-through-a-capture). Drag to look around and move with **ZQSD** on AZERTY, **WASD** on QWERTY or the arrow keys. Press **V** again to orbit from the same viewpoint.

**File → Create Gaussian Splat…** [trains a Gaussian PLY](specifications/GUIDE.md#train-a-capture) from calibrated images and sparse points. Full builds include OpenSplat with [Metal on Apple Silicon](specifications/GUIDE.md#full-build-on-apple-silicon) or [CUDA on Windows](specifications/WINDOWS.md#full-windows-build-with-cuda). The viewer stays responsive during training.

The [training CLI for AI agents](documentation/Splat-Workbench.md#training-jobs) accepts an image sequence or a prepared project. Run `--train-example` and `--train-schema` to discover the JSON contract. Jobs can reconstruct cameras, train with OpenSplat, reduce the model, add an optional spherical background and score HARFANG renders against reference images.

## Rebuild on Windows

Run [`rebuild.bat`](rebuild.bat) for a clean x64 Release build with OpenSplat and CUDA. The script runs the tests and installs the complete app in `../install/splat-workbench/` beside the HARFANG packages. See the [Windows build guide](specifications/WINDOWS.md#full-windows-build-with-cuda) for prerequisites and path overrides.

Run [`make-installer.bat`](make-installer.bat) to create a [Windows installer](specifications/WINDOWS.md#windows-installer) in `build/package/` with the illustrated PDF guide and Markdown CLI reference.

## Dependencies

- A C++14 compiler and CMake 3.26+, plus Ninja for the [macOS build script](rebuild.sh)
- [HARFANG 3D C++ SDK](specifications/INTEGRATION_SDK.md) with Dear ImGui, matching core shaders and the `assetc` toolchain, including `gauss_simplify`
- FFmpeg with libx264 for video export only
- Python and PyCOLMAP 4.2.1 for automatic reconstruction from raw image sequences only
- [OpenSplat](specifications/OPENSPLAT.md) for training, included with `macos-arm64-full` and `windows-x64-full` or supplied separately with the lightweight build
