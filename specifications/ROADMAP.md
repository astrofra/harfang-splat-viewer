# HARFANG Splat Viewer — Development roadmap

**Version 1.0** lets users open a 3D Gaussian splat capture, inspect it in real time, reduce its size, compare the result with the original, and export either version. The viewer works with one document in a single window. Users can open a file without creating a HARFANG project.

**Build the viewer as a standalone C++14 application.** Build and install the HARFANG C++ SDK first. A separate CMake project then links the viewer against the SDK’s installed `hg::` targets. Conversion tools run as separate processes. HARFANG Studio provides the visual reference.

**Implemented through M1 on macOS ARM64.** The [build and usage guide](../README.md) covers the standalone C++14 viewer, the Houseplant sample, and HGS2 navigation. The [SDK integration guide](INTEGRATION_SDK.md) records the package boundary and verification results. M2 will add asynchronous source import to the existing file picker and drop target.

**Version 0.2.0** adds switchable camera inertia and a [Windows x64 build and validation workflow](WINDOWS.md). The macOS arm64 release with the [blue owl eye icon](ICON.md) passed Apple notarization and Gatekeeper checks. The [live H.264 specification](LIVE_RECORDING.md) defines a separate video feature for recording a real-time walkthrough to an MP4 file with FFmpeg. Its implementation can start from the current Forward viewport.

## User workflow

1. **Open…** selects a local file. The viewer frames the capture and displays its format, splat count, and spherical harmonics (SH) degree.
2. **Optimize** applies the selected settings. For example, enter `50000` in **Max splats** to reduce the 113,648-splat Houseplant capture. The default keeps the original SH degree.
3. **Original / Optimized** switches between versions without moving the camera. Compare the actual splat count, file size, and frame time. Orbit around the capture to check silhouettes and fine detail in motion.
4. **Export As…** shows which version will be saved, the output format, and any expected loss of information. The viewer suggests a filename such as `plant-50000.ply`. Choose **Open Exported File** to inspect the saved file.

Users can also convert the original without optimizing it. Each optimization starts from the source. If an operation fails or the user cancels it, the last valid result remains available.

## Milestones and acceptance criteria

| Milestone | Deliverable | Acceptance test |
| --- | --- | --- |
| **M0 · SDK and tools** | Independent SDK and viewer builds, a shader package, and an automated C++14 test. | On a machine without HARFANG, Studio, or FABGen source checkouts, configure, link, and run the test against the installed SDK alone. Compile the shaders with the distributed tools. |
| **M1 · First render** | Window, Dear ImGui, classic Forward pipeline, orbit camera, and HGS2 loading. | Display `plant.hgs`. Test orbit, zoom, framing, resizing, HiDPI, and shutdown. Trigger a shader error and check that the viewer explains it. |
| **M2 · Open source files** | Native file picker, asynchronous PLY/SPLAT/SPZ import, statistics, and diagnostics. | Open each format in turn, then try a truncated file. The last valid capture stays visible. The viewer creates no files alongside the source. |
| **M3 · Optimization** | Splat budget, SH degree limit, GaussSimplify, cancellation, and fixed-camera comparison. | Reduce Houseplant from 113,648 to 50,000 splats. Try a different budget starting from the original. Check SH3 and antialiasing on Saari. |
| **M4 · First usable release** | Export the original or the optimized result as PLY or HGS2. | Reopen both files. Check count, coordinate frame, color, SH, and antialiasing. A failed write leaves the destination intact. |
| **M5 · Interchange formats** | SPLAT and SPZ v3 export, warnings about data loss, and independent validation. | Open each output in HARFANG and an independent reader. Confirm that SPLAT drops higher SH bands and that SPZ preserves the antialiasing flag. |
| **M6 · Version 1.0** | Windows x64 installer built with Inno Setup, standalone macOS package, regression tests, and an English user guide. | Install outside the development tree. Open, optimize, export, and reopen a capture offline without the SDK. On Windows, also test an upgrade and uninstall. |

**Suggested sequence** — M0 through M4 deliver the first complete workflow. Test SPZ encoding on a small, known dataset during M2 to identify compatibility issues ahead of M5. Start with macOS on Apple Silicon using Metal, then validate Windows x64 using Direct3D 11. These are the platforms covered by the engine’s local reference tests.

## File formats in version 1.0

| Format | Open | Planned export | Limitations to explain in the UI |
| --- | --- | --- | --- |
| Gaussian `.ply` | M2 · Graphdeco/Postshot, binary little-endian 1.0, `float` properties, SH0–SH3 | M4 · Float32 Gaussian PLY | Reject meshes, ASCII PLY, and incomplete SH bands. Preserve Gaussian attributes and the antialiasing comment. Arbitrary source properties may be lost. |
| `.splat` | M2 · 32 bytes per splat, no header | M5 · Same layout | Base color only (SH0), with byte-packed RGBA and rotation. No antialiasing flag. Warn before discarding information. |
| `.spz` | M2 · Gzip v2/v3 without extensions, SH0–SH3 | M5 · Gzip v3 | Quantized format. Preserve the axes, selected SH degree, and antialiasing. This SDK must explicitly reject v1, v4, extensions, and SH4. |
| `.hgs` | M1 · Native HGS2 | M4 · Float32 or quantized HGS2 | Rebuild HGS0/HGS1 files from their sources. Data lost through earlier reduction or quantization cannot be recovered. |

The SDK provides the importers and the HGS2 writer. **The viewer still needs export support for all three interchange formats.** Changing the output extension passed to `gsplatc` still produces HGS2 data.

## Dear ImGui interface

Keep all project documentation in English. Use English for application labels, tooltips, shortcut hints, messages, and dialogs. Native system dialogs follow the operating system’s language settings.

```text
 File    View    Help                                    plant.splat
 ────────────────────────────────────────────────────────────────────
 [Original] [Optimized]   [Frame All]  [Reset View]  │ Inspector
                                                    │
                                                    │ Source
                                                    │   SPLAT · SH 0
                                                    │   113,648 splats
                  3D viewport                       │
                                                    │ Optimize
                                                    │   Max splats   50000
                                                    │   Method       GaussSimplify
                                                    │   SH degree    Original
                                                    │   [Optimize]  [Reset]
                                                    │
                                                    │ Result
                                                    │   50,000 splats  −56%
                                                    │   [Export As…]
 ────────────────────────────────────────────────────────────────────
 Ready      Original 113,648      Optimized 50,000       Frame  — ms
```

- **Studio styling** — Use a graphite background (`#1D2024`), dark fields (`#2B2F35`), light text (`#E8EBEF`), blue accents (`#19A3F4`), nearly square corners, and thin dividers. Recalculate sizes from logical dimensions when display density changes. Use the Dear ImGui version bundled with the SDK.
- **Navigation** — Drag with the left mouse button to orbit, drag with the middle or right button to pan, and scroll to zoom. Press `I` to toggle inertia, `F` to frame the capture, `R` to reset the view, and `Ctrl/Cmd+O` to open a file. Suspend 3D controls while ImGui captures input.
- **Application states** — Show **Open Gaussian Splat…** when no file is open. During processing, display the current step, elapsed time, and **Cancel**. If the user changes settings, keep the values that produced the last result visible. Label any point-cloud preview **Points (debug)**.
- **Comparison** — Keep framing, field of view, background, orientation, and render settings identical. Display one version at a time. Report source file size, actual export size, and estimated GPU memory separately. A smaller file does not guarantee a higher frame rate.

## Implementation plan

### M0–M1 · Isolate the engine and display a capture

- Supply three versioned inputs independently of the viewer source code. The build needs the `cppsdk` package, the `assetc` distribution with its toolchain, and matching shaders from the `core` package. Keep engine and Studio source directories and private libraries out of the viewer build.
- Create a minimal scene with a perspective camera driven by `hg::TrackballController`, one `GaussianSplat` node, and a persistent `hg::SceneGaussianSplatRenderContext`. Use `hg::CreateForwardPipeline()` and the `hg::SubmitSceneToPipeline` overload that accepts this context.
- Load HGS2 with `hg::LoadGaussianSplatAssetFromFile`. Keep the file available for as long as the resource may need to read it again. Frame the capture using its bounds without changing exported coordinates. Surface rendering diagnostics, including missing GPU compute shader support.
- After the Forward pass, submit ImGui using the next free view ID and call `bgfx::frame()` once. Release the context, resources, pipeline, and ImGui before shutting down the renderer.

### Camera inertia

The [C++ navigation controller](../src/navigation.cpp) follows the three Lua controllers in `interactive-book/app/projects/saari`. HARFANG's trackball supplies the raw movement. Filter angular velocity in camera space and pan velocity in world space with a 60 ms response and exponential damping of 5 per second. Cap speeds at 3 radians per second for rotation and three camera distances per second for translation. Apply a critically damped spring with angular frequency 20 per second to log distance for proportional zoom.

The toolbar and **View → Inertia** share one session setting, enabled at launch. Clear momentum on a new gesture, focus loss, UI capture, framing, reset, capture replacement, disabling inertia and stalls longer than 100 ms. Keep direct input available on slow frames. The [reference test](../tests/navigation_tests.cpp) checks a 60 Hz Saari trajectory and compares coasting at 30 and 120 Hz without requiring the Lua runtime.

### M2–M3 · Preserve the original and generate an optimized version

```text
 PLY / SPLAT / SPZ ── gsplatc ───────────────────────► original.hgs (float32)
 Unmodified source ── gsplatc + gauss_simplify ─────► optimized.hgs (float32)
 Existing HGS2     ── direct load ───────────────────► original
 Selected version  ── SDK CPU read ──────────────────► verified export
```

1. Compile application assets with `assetc` at build time. For a single user file, invoke its converter `gsplatc` directly in a private temporary directory. Avoid scanning the user’s directory or writing a `.meta` file next to the capture.
2. Keep the original and at most one active result. Give each job a unique path and generation number. Discard stale results after cancellation or a document change. Run subprocesses off the render thread, pass arguments without a shell, capture errors, and clean up temporary files. Keep scene changes and GPU operations on the main thread.
3. **Max splats** defaults to `0`, which keeps every splat. Skip merging when the target is at least the available count. For smaller targets, default to the HARFANG fork of GaussSimplify. Offer **Uniform** as an explicit faster option. If the reducer is missing or fails, report the error without silently switching methods.
4. **SH degree** limits the retained bands from 0 to the source degree. Never synthesize missing coefficients. Defer HGS quantization until the final export. Keep the original SH degree for the first comparison so that users can judge the effect of count reduction alone.
5. To optimize an HGS2 file opened directly, read its available attributes and pass them through the float32 PLY writer planned for M4. This step is necessary because `gsplatc` cannot read HGS input. Restore the imported model’s provenance, normalization state, and antialiasing flag in the resulting HGS file. Apply the budget to the available splat count.

**Import limits** — Each model can contain up to 2,097,152 retained splats and 512 MiB of expanded canonical data. At SH3, each splat uses 304 bytes, which limits the model to 1,766,022 splats. The external reducer must first import the full source at the requested SH degree. If that exceeds the limits, offer a lower SH degree or uniform sampling with an explicit cap. Clearly mark a reduced preview so users can distinguish it from the full original.

### M4–M5 · Export the selected version

Read the validated version with `hg::ReadGaussianSplatDataFromFile`. Export the attributes in `hg::GaussianSplatData` independently of camera and display settings.

- **PLY** — Write centers, base colors, `f_rest_*` coefficients grouped by channel, logarithmic scales, opacity as a bounded logit, WXYZ quaternions, and `comment postshot.anti_aliasing=0|1`. Implement this layout using public SDK types. The internal `gsplatc` function `WriteInterchange` is unavailable through the installed SDK.
- **HGS2** — Use `hg::WriteGaussianSplatDataToFile`. Offer **Compact** (quantized) and **Float32**. Report the actual output size and any available quantization error measurements.
- **SPLAT** — Write positions and linear scales as little-endian float32 values, followed by RGBA derived from base color and opacity, then the packed WXYZ rotation. Check that the file contains `32 × N` bytes and flag out-of-range colors.
- **SPZ** — First test the installed fork’s gzip v3 output with the splat count unchanged and pruning disabled. The local test showed that this path loses the antialiasing flag. Restore it from the selected version and check the attributes after reimport. If conversion changes the geometry beyond the expected quantization error, use a separate v3 encoder. Never run another reduction during export.

Write a temporary file next to the destination and reopen it with the corresponding reader. After confirming any overwrite with the user, replace the destination atomically. Reject any destination that resolves to the source file, including aliases. If export fails, preserve the previous file and explain how to resolve the error.

### M6 · Build the Windows installer with Inno Setup

Add a Windows-only `installer` target to the viewer’s CMake project. It should produce a single offline installer named `Harfang-Splat-Viewer-<version>-win64-Setup.exe` from a clean Release install. The [Windows packaging steps](INTEGRATION_SDK.md#windows-x64-installer) specify the files to include and how to invoke the compiler.

Use an English setup wizard with a Start menu shortcut and an optional desktop shortcut. Preserve existing file associations. Keep settings, caches, captures, and exports outside the installation directory so upgrades and removal leave user data intact.

## Version 1.0 acceptance checklist

- [ ] Install the viewer on a machine without the source trees or development SDK. Test a path containing spaces and accented characters.
- [ ] Run the Inno Setup installer on a clean Windows x64 machine offline. Launch from the Start menu, reduce Houseplant to 50,000 splats, export it, and reopen the result.
- [ ] Upgrade over the previous Windows release. Verify that only one application entry remains and preferences survive. Uninstall and check that application files and shortcuts are gone while user captures and exports remain intact.
- [ ] Open every input format with and without optimization. Test `0 = all`, a smaller target, an oversized target, cancellation, and a missing reducer.
- [ ] Reopen each exported format. Use a known asymmetric dataset to check count, axes, opacity, quaternion equivalence up to sign, SH bands, and antialiasing according to each format’s capabilities.
- [ ] Compare fixed views and an orbit around Houseplant (SH0) and Saari (SH3). Measure load time, reduction time, output size, memory use, and frame time on the same machine. Inspect silhouettes, holes, and view-dependent color changes.
- [ ] Test read failures, a full disk, a write-protected destination, and closing the application during processing. Verify that the original files remain unchanged.

**After version 1.0** — Evaluate batch processing, spatial cropping, and transforms baked into exports. Scene editing, Gaussian splat training, and the Forward AAA pipeline are outside the initial scope.
