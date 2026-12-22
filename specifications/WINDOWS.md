# Windows x64 port

**Target** · Visual Studio 2022, x64, C++14, Release, Direct3D 11. Use a Windows desktop with GPU compute support for rendering tests.

**Verification so far** · Windows x64 Release was built with Visual Studio 2026 and the installed HARFANG 3.4.0 SDK. MSVC compilation, DX11 asset compilation, desktop rendering, relocation and the [OpenSplat training checks](OPENSPLAT.md) passed.

## Full Windows build with CUDA

Install the three HARFANG packages below, Visual Studio with the x64 C++ tools, CMake 3.26 or newer, Git, Ninja on `PATH`, CUDA Toolkit 13.0 and an NVIDIA driver compatible with CUDA 13. For a full rebuild from the repository root, run

```powershell
.\rebuild.bat
& "..\install\splat-workbench\splat-workbench.exe"
```

[`rebuild.bat`](../rebuild.bat) uses the Visual Studio generator selected by CMake. It cleans and rebuilds Release, runs CTest, then installs the application, assets, tools, DLLs and licenses. A failed build or test stops the script before installation. The script locates the workspace relative to its own directory and reuses the downloaded dependencies in `../build/splat-workbench-full/` or the existing `../build/splat-viewer-full/` tree.

Set `HG_DIST` to select another HARFANG distribution or `INSTALL_DIR` to choose another installation root. Both default to `../install/`. The script adds `splat-workbench/` under the installation root. Use `BUILD_DIR` to select a build tree, `BUILD_JOBS` to limit parallel jobs or `VIEWER_GPU_TESTS=OFF` to skip windowed tests. The trainer still requires CUDA. For Visual Studio 2026 the script looks for the CUDA host compiler under `../deps/msvc-14.44/Contents/VC/Tools/MSVC/14.44.*`. Set `VIEWER_OPENSPLAT_MSVC_DIR` to override it.

To package the application under `dist/` with Visual Studio 2022, use the `windows-x64-full` preset.

```powershell
cmake --workflow --preset windows-x64-full
cmake --install build/windows-x64-full --config Release --component viewer
& ".\dist\windows-x64-full\splat-workbench.exe"
```

The first configure downloads the LibTorch 2.10.0 cu130 and OpenCV 4.11.0 archives (about 2 GB) and verifies their SHA-256 hashes. The build checks out OpenSplat 1.2.2 at `2b90bb4` and builds its CUDA executable with Ninja. Keep space for the dependencies, build tree, installation and a temporary copy during the relocation test. The installed trainer adds about 2.7 GB.

On Visual Studio 2026, CUDA 13.0 needs a compatible host compiler. For example, from the parent workspace, point the trainer at MSVC 14.44 while leaving the viewer on the default toolset. Adjust the toolset path to match the local installation.

```powershell
cmake -S splat-workbench -B build/splat-workbench-full -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_CONFIGURATION_TYPES=Release -DBUILD_TESTING=ON -DVIEWER_GPU_TESTS=ON `
  -DVIEWER_BUNDLE_OPENSPLAT=ON "-DCMAKE_INSTALL_PREFIX=$PWD/install/splat-workbench" `
  "-DVIEWER_OPENSPLAT_MSVC_DIR=$PWD/deps/msvc-14.44/Contents/VC/Tools/MSVC/14.44.35207"
cmake --build build/splat-workbench-full --config Release --parallel
ctest --test-dir build/splat-workbench-full -C Release --output-on-failure
cmake --install build/splat-workbench-full --config Release --component viewer
```

The build detects the first GPU's compute capability through `nvidia-smi`. To target another GPU or build on a host without one, set `-DVIEWER_OPENSPLAT_ARCH=89` for an RTX 4060 or supply the appropriate value for the target. Set `VIEWER_OPENSPLAT_JOBS` to limit compiler concurrency (default 3). For offline builds, point `VIEWER_OPENSPLAT_SOURCE_DIR` at a local checkout and `VIEWER_OPENSPLAT_DOWNLOAD_DIR` at a populated archive cache containing `libtorch-cu130.zip`, `libtorch-2.10.0-LICENSE.txt` and `opencv-4.11.0-windows.exe`.

Move the entire installation folder together. The viewer finds `tools/opensplat/opensplat.exe` relative to its own executable. The worker's DLLs live next to it, and notices are under `licenses/OpenSplat/`. No separate trainer installation or global `PATH` changes are needed. See [licensing and distribution](OPENSPLAT.md#licensing-and-distribution) before publishing binaries. The lightweight `windows-x64` preset below keeps training dependencies out of the build.

## Windows installer

After `rebuild.bat`, run the following command with Python 3.8+ and [Inno Setup](https://jrsoftware.org/isdl.php) 7 or 6.3+ available on the build PC.

```powershell
.\make-installer.bat
```

The script updates the Release build and writes `build/package/Splat-Workbench-<version>-win64-Setup.exe`. It uses the same `BUILD_DIR` as `rebuild.bat`. To package the full preset instead, set `$env:BUILD_DIR = "build/windows-x64-full"` first. Set `ISCC` to the path of `ISCC.exe` for a custom compiler location. The script also searches `PATH`, the standard installation folders and `out/inno/` for a portable compiler.

Setup installs for the current user. The Start menu contains Workbench and both manuals from `documentation/`. The desktop shortcut is optional. The full build includes the CUDA trainer and requires a compatible NVIDIA driver for training. FFmpeg for video and Python with PyCOLMAP for raw image reconstruction remain optional external tools.

## Build from a published SDK

Install Visual Studio 2022 with **Desktop development with C++**, the Windows SDK and CMake 3.26 or newer. The viewer expects the following packages from the same HARFANG revision. By default, the `install` directory and the viewer checkout are siblings.

```text
install/
  cppsdk/
    cmake/harfangConfig.cmake
    cmake/cppsdkTargets*.cmake
    include/engine/
    include/extern/imgui/
    lib/Release/
    bin/Release/
  assetc/
    assetc.exe
    toolchains/host-windows-x64-target-windows-x64/
      shaderc.exe
      gsplatc.exe
      gauss_simplify.exe
      vcomp140.dll
      licenses/
  core-package/
    core/gaussian_splatting/
    core/shader/
```

Keep all runtime DLLs from the vendor packages beside their respective tools. CMake reads the SDK's exported `HG_GRAPHIC_API` and `HG_TARGET_PREFIX` and requires `DX11` and `windows-x64`. The [preset](../CMakePresets.json) selects the x64 compiler. The [asset build](../cmake/Assets.cmake) runs `assetc.exe -api DX11 -platform windows` and includes the compute shaders and both ImGui programs.

From a PowerShell window in the viewer repository, run the following commands.

```powershell
cmake --workflow --preset windows-x64
cmake --install build/windows-x64 --config Release --component viewer
& ".\dist\windows-x64\splat-workbench.exe"
```

The workflow configures, builds and runs CTest. The install step stages the application, SDK DLLs, compiled assets, GaussSimplify, the OpenMP runtime and licenses in `dist/windows-x64`. With a different SDK location, use the individual preset steps instead.

```powershell
cmake --preset windows-x64 -DHG_DIST="D:/HARFANG SDK/install"
cmake --build --preset windows-x64
ctest --preset windows-x64
cmake --install build/windows-x64 --config Release --component viewer
```

On a headless agent, add `-DVIEWER_GPU_TESTS=OFF` to the configure step. This still tests loading, navigation, reduction, HGS2 and PLY round trips, installation, DLL presence, asset packaging and process startup. A desktop run with GPU tests enabled is required to validate rendering.

## Preparing the supplier packages

Skip this section when the three Windows packages are already available. These commands belong to the separate HARFANG build. Run them in a supplier workspace with the engine submodules, FABGen and its Python environment available. Keep each SDK revision in a fresh install directory. Use matching MSVC toolsets and runtime settings for the producer and consumer.

```powershell
$prefix = Join-Path $PWD "install"
$common = @(
  "-G", "Visual Studio 17 2022", "-A", "x64",
  "-DCMAKE_INSTALL_PREFIX=$prefix", "-DHG_FABGEN_PATH=$PWD/FABGen",
  "-DHG_GRAPHIC_API=DX11", "-DHG_USE_GLFW=ON",
  "-DHG_BUILD_ASSIMP_CONVERTER=OFF", "-DHG_BUILD_FBX_CONVERTER=OFF",
  "-DHG_BUILD_GLTF_IMPORTER=OFF", "-DHG_BUILD_GLTF_EXPORTER=OFF",
  "-DHG_BUILD_LEGACY_ARCHIVE=OFF", "-DHG_ENABLE_XMP_AUDIO=OFF",
  "-DHG_SCENE_PHYSICS_BACKEND=none", "-DHG_ENABLE_RECAST_DETOUR_API=OFF"
)
cmake -S harfang3d -B build/hg-sdk @common -DHG_BUILD_CPP_SDK=ON -DHG_BUILD_ASSETC=OFF
cmake --build build/hg-sdk --config Release --target engine --parallel
cmake --install build/hg-sdk --config Release

cmake -S harfang3d -B build/hg-tools @common -DHG_BUILD_CPP_SDK=OFF -DHG_BUILD_ASSETC=ON -DHG_BUILD_GAUSS_SIMPLIFY=ON
cmake --build build/hg-tools --config Release --target assetc --parallel
cmake --install build/hg-tools --config Release --component assetc
cmake -E copy_directory harfang3d/core-package "$prefix/core-package"
```

The full SDK install supplies the CMake package and ImGui headers. The tool build also prepares the HARFANG fork of GaussSimplify for the optimization inspector. Its first build may download dependencies and requires OpenMP. See the [SDK guide](INTEGRATION_SDK.md) for the separation between the producer and viewer.

## Native acceptance

- [ ] Build from a fresh checkout with just the three installed packages. Confirm the application starts without a console window. Check that the [blue owl eye](ICON.md) appears in Explorer, the title bar and the taskbar. Check that the status bar reports **Forward / Direct3D 11** and that Houseplant submits 113,648 splats.
- [ ] Run `sdk_and_camera`, `navigation`, `optimization`, `forward_smoke` and `installed_viewer`. The last test moves a clean installation to a path containing spaces and accents, starts it from an unrelated directory and reduces an external `.HGS` file when GPU tests are enabled.
- [ ] Run `.\dist\windows-x64\splat-workbench.exe --render examples\inspect.json`. Check redirected JSON, foreground bounds, image orientation and GPU readback on DX11. Run `examples\motion.json` with FFmpeg on `PATH` and verify the MP4 and numbered depth frames.
- [ ] Run GaussSimplify and Uniform on Houseplant. Test cancellation, **C**, HGS2 and PLY export and a Unicode temporary directory. Check that the helper runs without a console window.
- [ ] Test Explorer, the file picker, drag and drop, and a quoted command-line path. The [Unicode entry point](https://learn.microsoft.com/en-us/windows/win32/learnwin32/winmain--the-application-entry-point) and [argument parser](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-commandlinetoargvw) pass UTF-8 paths to HARFANG. Check cancellation and invalid files.
- [ ] Move between 100%, 150% and 200% displays. Verify font size, toolbar hit testing, pan direction and cursor alignment with the [per-monitor DPI manifest](../packaging/windows/viewer.manifest). Verify **I**, **F**, **R** and **Ctrl+O**.
- [ ] Begin a drag near the edge of the 3D view. Check that Fly, orbit and pan continue across several screen widths. Verify that releasing the button or pressing **Esc** restores the pointer at the starting point. Switch applications during a drag and check that the pointer stays free on return. With the window focused, check Fly movement keys with the pointer outside the window.
- [ ] Run the [installer](#windows-installer) on a clean x64 machine without development tools. Check the MSVC runtime, SDK DLLs and shader dependencies. Test a missing compute shader in a disposable copy.
