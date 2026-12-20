# HARFANG C++ SDK integration

This guide covers milestones M0 through M4 of the [development roadmap](ROADMAP.md) and records the checks performed on December 19, 2026.

**C++14 compatibility was verified on macOS ARM64.** The [viewer](../README.md) builds against the installed HARFANG 3.4.0 SDK and renders HGS2 captures in a Metal window with the classic Forward pipeline and Dear ImGui. The [Windows x64 guide](WINDOWS.md) covers the equivalent SDK build, presets and remaining native tests.

## Boundary between the two projects

| HARFANG build output | How the viewer uses it |
| --- | --- |
| `cppsdk/` | CMake package, public headers, libraries, and shared dependencies. The viewer links to HARFANG exclusively through this package. |
| `assetc/` | Executable tools built from the same revision. `assetc`, `shaderc` and `gsplatc` prepare application assets. The viewer uses the installed `gauss_simplify` executable for merging. |
| `core-package/core/` shader bundle | The matching HARFANG asset package or its shader subset. Prepare it once when packaging HARFANG so the viewer can compile it without an engine checkout. |

The viewer’s CMake project must never call `add_subdirectory` on HARFANG, download its sources, include private directories, or search for libraries in a previous `build/` directory. Configuration should fail with a clear error if the SDK is incomplete. To verify independence, rebuild the viewer using only its own repository and the three packages above.

In the revision reviewed, `harfang3d-studio/CMakeLists.txt` calls `add_subdirectory("${HG_SRC_DIR}" harfang)`. Use Studio’s inspector behavior and the dimensions in `studio/core/ui_theme.cpp` as design references. Adopting Studio’s build process would make the viewer depend on the engine source tree.

## 1. Build and install the SDK before configuring the viewer

This example uses Ninja on macOS with Apple Silicon. Run it from the directory containing `harfang3d/`, `FABGen/`, and `harfang-splat-viewer/`. This step requires the engine submodules and a working Python environment for FABGen. It can start from an empty build directory.

```sh
cmake -S harfang3d -B build/hg-sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PWD/install" \
  -DHG_FABGEN_PATH="$PWD/FABGen" \
  -DPython3_EXECUTABLE="$PWD/.venv-fabgen/bin/python3" \
  -DHG_BUILD_CPP_SDK=ON -DHG_BUILD_ASSETC=OFF -DHG_GRAPHIC_API=MTL \
  -DHG_BUILD_ASSIMP_CONVERTER=OFF -DHG_BUILD_FBX_CONVERTER=OFF \
  -DHG_BUILD_GLTF_IMPORTER=OFF -DHG_BUILD_GLTF_EXPORTER=OFF \
  -DHG_BUILD_LEGACY_ARCHIVE=OFF -DHG_ENABLE_XMP_AUDIO=OFF \
  -DHG_SCENE_PHYSICS_BACKEND=none -DHG_ENABLE_RECAST_DETOUR_API=OFF
cmake --build build/hg-sdk --config Release --target engine --parallel 6
cmake --install build/hg-sdk --config Release
```

**Installation detail for this revision** — `HG_BUILD_CPP_SDK=ON` enables SDK generation. With Ninja, the `engine` target builds the engine and its dependencies. The name `cppsdk` refers to an installation component. Installing only `--component cppsdk` omitted `harfangConfig.cmake`, `harfangConfigVersion.cmake`, and the ImGui headers. A full install of the dedicated SDK configuration above includes all three.

Check that `install/cppsdk/` contains the following files and directories.

- `cmake/harfangConfig.cmake` and `cmake/cppsdkTargets*.cmake`
- `include/engine/scene_gaussian_splat.h` and `include/extern/imgui/imgui.h`
- Libraries for the requested build configuration under `lib/` and `bin/`

Record the engine revision, architecture, graphics API, and build configuration with each package.

## 2. Link against the installed package

The [viewer CMake project](../CMakeLists.txt) consumes the installed package directly. For a minimal diagnostic probe without the viewer or shader tools, create a separate directory and save the following file as `CMakeLists.txt`.

```cmake
cmake_minimum_required(VERSION 3.26)
project(sdk_probe LANGUAGES CXX)
set(HG_CPPSDK_PATH "" CACHE PATH "Installed HARFANG cppsdk directory")
find_package(Threads REQUIRED)
find_package(harfang CONFIG REQUIRED COMPONENTS cppsdk
             PATHS "${HG_CPPSDK_PATH}" NO_DEFAULT_PATH)

add_executable(sdk_probe main.cpp)
set_target_properties(sdk_probe PROPERTIES
    CXX_STANDARD 14 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_link_libraries(sdk_probe PRIVATE hg::engine)
if(APPLE)
    set_target_properties(sdk_probe PROPERTIES INSTALL_RPATH "@loader_path")
endif()
install(TARGETS sdk_probe RUNTIME DESTINATION bin COMPONENT viewer)
install_cppsdk_dependencies(bin viewer)
```

The imported `hg::engine` target already brings in `hg::platform`, `hg::foundation`, `hg::imgui`, bgfx, and Lua. The test linked successfully against this target alone. On macOS, `hg::foundation` references `Threads::Threads`. Calling `find_package(Threads REQUIRED)` first resolves that dependency. When switching SDKs, start with a fresh build directory and verify that `harfang_DIR` points to the intended package.

Save the following file as `main.cpp` to test loading without opening a window.

```cpp
#include <engine/dear_imgui.h>
#include <engine/gaussian_splat_data.h>
#include <engine/scene_forward_pipeline.h>
#include <engine/trackball_controller.h>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const auto result = hg::ReadGaussianSplatDataFromFile(argv[1]);
    if (!result.ok) {
        std::cerr << result.message << '\n';
        return 1;
    }
    const auto &data = result.data;
    std::cout << "ImGui " << ImGui::GetVersion()
              << " | source " << data.source_count << " | retained " << data.count
              << " | SH " << data.sh_degree << " | AA " << data.antialiased << '\n';
    return 0;
}
```

From the directory containing both files, set `HG_CPPSDK_PATH` to the absolute path of `install/cppsdk` and `MODEL` to the absolute path of an HGS2 file. Then build, install, and run the test.

```sh
cmake -S . -B out -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DHG_CPPSDK_PATH="$HG_CPPSDK_PATH" -DCMAKE_INSTALL_PREFIX="$PWD/package"
cmake --build out --verbose
cmake --install out --config Release --component viewer
./package/bin/sdk_probe "$MODEL"
```

On the test machine, the install step placed `libglfw3.dylib` and `liblua54.dylib` alongside the executable. The program still loaded the file after the package moved to a path containing spaces and accented characters. Leave the development SDK out of the end-user distribution.

## 3. Package tools and shaders separately

The SDK build above leaves existing tools untouched. To rebuild them, use **a separate CMake build directory** with `HG_BUILD_CPP_SDK=OFF`, `HG_BUILD_ASSETC=ON`, and `HG_BUILD_GAUSS_SIMPLIFY=ON`. Keep the remaining minimal options from step 1. Build the `assetc` target and install the `assetc` component. HARFANG’s build defines the dependencies on `gsplatc` and `gauss_simplify_external`.

- **C++ standards** — The viewer uses C++14. The `gsplatc` and `gauss_simplify` executables use C++17. GaussSimplify builds as an external project with CMake 3.26 or later and OpenMP. Keep the pinned fork revision, its license notices, and the OpenMP runtime. The first tool build may download dependencies.
- **Shader bundle** — When packaging HARFANG, include `core/gaussian_splatting/*`, `core/shader/*.sh`, and the `_vs.sc`, `_fs.sc`, and `_varying.def` files for both `imgui` and `imgui_image`. Preserve the directory structure so relative includes resolve. See `harfang3d/tools/package_gaussian_splatting.cmake` for a working example. The `cppsdk/` installation does not include this bundle automatically.
- **Viewer build** — Combine the shader bundle with the viewer’s own assets and run `assetc -api MTL -platform osx assets assets_compiled`. On Windows, use `-api DX11 -platform windows`. At startup, mount only compiled assets. Resolve package and executable paths relative to the application, independently of the current working directory.
- **Distribution** — The [reducer packaging target](../cmake/Reducer.cmake) reads `assetc/toolchains/host-…-target-…/`. It installs GaussSimplify with its OpenMP runtime in `Contents/Helpers` on macOS or `tools/` on Windows and copies the matching license notices. The viewer handles user files through the public SDK and a float PLY interchange writer. Only the build needs `gsplatc`. Sign the bundled helper and its OpenMP library before signing any future macOS release.

To publish the full matching core package from the workspace root, run the following command as part of the HARFANG packaging step. The viewer reads only the installed copy. Use a fresh package directory when changing revisions.

```sh
cmake -E copy_directory harfang3d/core-package install/core-package
```

Once all three packages are available, follow the [viewer build instructions](GUIDE.md#build-on-macos). The [asset build](../cmake/Assets.cmake) selects the required shaders and compiles the bundled Houseplant source. Its `.meta` settings apply a 180° X rotation and preserve all 113,648 splats.

To reproduce the reference reduction on the development machine, run the following commands from the workspace root.

```sh
tools="$PWD/install/assetc/toolchains/host-darwin-arm64-target-darwin-arm64"
samples="$PWD/harfang3d/tutorials/resources/gaussian_splatting/source"
work="$(mktemp -d)"
"$tools/gsplatc" "$samples/plant.splat" "$work/plant.hgs" \
  --storage float32 --max-count 50000 --sh-degree 3 \
  --gauss-simplify "$tools/gauss_simplify"
printf '%s\n' "$work/plant.hgs"
```

An equivalent test `.meta` file sets `profiles.default` to use `type = gaussian-splat`, `storage = float32`, `reduction = gauss-simplify`, `max-count = 50000`, `sh-degree = 3`, and `normalize = false`. Calling `gsplatc` directly for a single file avoids creating this metadata. It invokes the fork with `--metric appearance --opacity-mode coverage --prune-threshold 0` and restores source provenance and the antialiasing flag when writing HGS2.

### Windows x64 installer

For M6, add a Windows-only CMake target named `installer` to the viewer repository. The planned release command assumes the [Windows x64 preset](WINDOWS.md) has been configured against the installed SDK.

```powershell
cmake --build build/windows-x64 --config Release --target installer
```

1. **Stage the release.** Build the viewer and its Direct3D 11 assets. Run `cmake --install build/windows-x64 --config Release --component viewer --prefix build/package/win64` into an empty staging directory. Keep packaging independent of HARFANG and Studio source trees.
2. **Check the payload.** Include the viewer executable, compiled assets, `tools/gauss_simplify.exe`, required DLLs (including the MSVC and OpenMP runtimes where needed), the project license, and third-party notices. Check that each executable can resolve its dependencies offline. Exclude SDK headers, build tools such as `assetc` and `shaderc`, source assets, and temporary files.
3. **Generate the script.** Use CMake’s `configure_file(... @ONLY)` to generate `install.iss` from a viewer-owned `packaging/windows/install.iss.in`. Set `AppVersion` from `PROJECT_VERSION`. Assign a unique [Inno Setup AppId](https://jrsoftware.org/inno-setup/documentation/topic_setup_appid.htm) to the viewer and keep it stable across upgrades. Set both `ArchitecturesAllowed` and `ArchitecturesInstallIn64BitMode` to `x64compatible`. Package only the verified staging directory.
4. **Compile and verify.** Locate the [Inno Setup command-line compiler](https://jrsoftware.org/inno-setup/documentation/topic_compilercmdline.htm) (`ISCC.exe`) on the Windows packaging machine. Run it on the generated script and write `Harfang-Splat-Viewer-<version>-win64-Setup.exe` to `build/package/`. Fail the installer target if the compiler or a required file is missing, compilation fails, or no fresh installer appears. Ordinary viewer builds should work without Inno Setup.

Validate installation, upgrade, and removal using the [version 1.0 acceptance checklist](ROADMAP.md#version-10-acceptance-checklist). The installer is a planned deliverable.

## 4. Test results and limitations

The reference environment used HARFANG `b5b633f` (3.4.0), Studio `f81ee30`, FABGen `bbfd559`, Apple Clang 15, CMake 4.5.1, Ninja, and Dear ImGui 1.87. The tests used a fresh Release build of the SDK and the existing conversion tools in `install/assetc`. The installed reducer reports version 0.2.0. HARFANG pins the Astrofra `harfang-quality` fork to `ba1d478439ba9d50cb910310373a0c34f3224889`.

| Check | Observed result |
| --- | --- |
| Independent SDK consumer | Compiled with `-std=c++14`. The compile and link commands contained no paths to the engine or Studio source trees. A separate test translation unit linked calls to the Forward overload that takes a Gaussian splat context. |
| Isolated viewer build | Copied the viewer and the three published packages into a temporary directory. Configured, built, ran both CTest tests, and installed. After moving the SDK and viewer project away, the app opened an external HGS2 file with spaces, accents and an uppercase extension. |
| Metal assets | `assetc` compiled the Gaussian splat shaders and both ImGui programs without errors. |
| Optimization in 0.3.0 | The packaged helper reduced Houseplant to 50,000 splats. The quantized HGS2 size went from 1,965,563 to 872,451 bytes. Verified interruption, uniform resampling from the original, SH3 truncation, provenance and HGS2/PLY round trips. |
| SH3 reduction in 0.3.0 | With the Metal viewport active, both the native HGS2 and raw SPZ inputs went from 1,307,339 to 50,000 splats with SH3. The test switched between both versions, exercised point preview and returned to native rendering. |
| Navigation in 0.2.0 | Compared the C++ controller with a reference Lua implementation running on HARFANG 3.4.0. The orbit, pan, coasting and wheel reversal samples agreed within 0.00002 per tested component. |
| Install and relocation in 0.2.0 | The CTest suite passed with Ninja and Ninja Multi-Config on macOS. The installed app opened an external HGS2 file after relocation to a directory with spaces and accented characters. |
| macOS arm64 release 0.2.0 | Signed both embedded libraries and the app with Developer ID, secure timestamps and Hardened Runtime. Apple accepted the submission with no issues. After stapling the ticket and creating the final ZIP, the extracted app passed signature verification, ticket validation, Gatekeeper, `syspolicy_check distribution` and the Forward smoke test. The 1024 px icon matched the approved V4 artwork pixel for pixel. |
| Forward and HiDPI | Rendered Houseplant (113,648 splats, SH0) and a larger HGS2 capture (1,307,339 splats, SH3). Verified the rendered frames, GPU submissions, orbit, zoom, reset and the point preview. Resizing the window to 900 × 600 logical units yielded a 1,800 × 1,200 framebuffer. |
| Failure handling | The CPU test kept the previous document after a truncated HGS2, an unsupported extension, and a missing file. In a separate app copy, removing `project.sc` displayed a shader error with recovery instructions and failed the smoke test. |
| Houseplant, SPLAT SH0 | 113,648 → 50,000 splats. In this run, `assetc` and a direct call to `gsplatc` produced byte-identical float32 HGS2 files. |
| SPZ v3, SH3 | 1,307,339 → 50,000 splats. The C++14 consumer read back the original source count, SH degree 3, and the enabled antialiasing flag. Visual quality at this budget remains unassessed. |
| Missing reducer | A zero target produced the same output as a full import. A target of 50,000 resulted in an explicit error and no output file. |
| Exploratory export with the fork | The input was a synthetic PLY containing 128 SH3 splats with antialiasing enabled. The target was 128 with pruning disabled. After reimport, PLY and gzip SPZ v3 retained the count and SH degree but lost the antialiasing flag. SPLAT returned SH0 as expected. |

**Implications for M5** — Check the SPZ version in the output file itself. The [SPZ format documentation](https://github.com/nianticlabs/spz#file-format) also covers v4 with Zstandard compression, which this HARFANG revision’s gzip v2/v3 reader cannot decode. Add an asymmetric test dataset with nonzero rotations and SH coefficients to detect axis flips. A successful reload alone cannot establish visual fidelity.

The installed headers `engine/gaussian_splat_data.h`, `engine/scene_gaussian_splat.h`, `engine/scene_forward_pipeline.h`, and `engine/dear_imgui.h` define the public APIs. For package maintenance, consult `harfang/cmake/harfangConfig.cmake.in`, `tools/gauss_simplify/README.md`, `tools/gsplatc/cook.cpp`, and `doc/doc/man.AssetCompiler.md` in the HARFANG repository. The viewer build has no dependency on these reference files.
