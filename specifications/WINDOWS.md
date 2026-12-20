# Windows x64 port

**Target** · Visual Studio 2022, x64, C++14, Release, Direct3D 11. Use a Windows desktop with GPU compute support for rendering tests.

**Verification so far** · Windows x64 Release was built with Visual Studio 2026 and the installed HARFANG 3.4.0 SDK. MSVC compilation, DX11 asset compilation, desktop rendering, relocation and the [OpenSplat training checks](OPENSPLAT.md) passed.

For a local Windows build from the parent directory using Visual Studio 2026, the following commands use the same SDK packages described below. Omit the optional trainer fallback for a portable build. OpenSplat and its runtime libraries stay in their own directory.

```powershell
cmake -S harfang-splat-viewer -B build/splat-viewer-cmake -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_CONFIGURATION_TYPES=Release -DBUILD_TESTING=ON -DVIEWER_GPU_TESTS=ON `
  "-DCMAKE_INSTALL_PREFIX=$PWD/install/harfang-splat-viewer" `
  "-DVIEWER_OPENSPLAT_DEFAULT=$PWD/install/opensplat/opensplat.exe"
cmake --build build/splat-viewer-cmake --config Release --parallel
ctest --test-dir build/splat-viewer-cmake -C Release --output-on-failure
cmake --install build/splat-viewer-cmake --config Release --component viewer
```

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
& ".\dist\windows-x64\harfang-splat-viewer.exe"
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
- [ ] Run `.\dist\windows-x64\harfang-splat-viewer.exe --render examples\inspect.json`. Check redirected JSON, foreground bounds, image orientation and GPU readback on DX11. Run `examples\motion.json` with FFmpeg on `PATH` and verify the MP4 and numbered depth frames.
- [ ] Run GaussSimplify and Uniform on Houseplant. Test cancellation, **C**, HGS2 and PLY export and a Unicode temporary directory. Check that the helper runs without a console window.
- [ ] Test Explorer, the file picker, drag and drop, and a quoted command-line path. The [Unicode entry point](https://learn.microsoft.com/en-us/windows/win32/learnwin32/winmain--the-application-entry-point) and [argument parser](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-commandlinetoargvw) pass UTF-8 paths to HARFANG. Check cancellation and invalid files.
- [ ] Move between 100%, 150% and 200% displays. Verify font size, toolbar hit testing, pan direction and cursor alignment with the [per-monitor DPI manifest](../packaging/windows/viewer.manifest). Verify **I**, **F**, **R** and **Ctrl+O** and test loss of focus during a drag.
- [ ] On a clean x64 machine without development tools, check the MSVC runtime, SDK DLLs and shader dependencies. Test a missing compute shader in a disposable copy. Reuse this validated installation tree for the [planned Inno Setup installer](INTEGRATION_SDK.md#windows-x64-installer).
