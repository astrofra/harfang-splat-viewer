# Train a Gaussian splat with OpenSplat

**Status** · **File → Create Gaussian Splat…** opens the [training dialog](GUIDE.md#train-a-capture). Full builds for [Apple Silicon](GUIDE.md#full-build-on-apple-silicon) and [Windows](WINDOWS.md#full-windows-build-with-cuda) include OpenSplat. The lightweight build can use a separate executable.

Run [WebODM/OpenSplat](https://github.com/WebODM/OpenSplat) as a local worker process. OpenSplat handles training. HARFANG handles display, optimization and export. A binary Gaussian PLY carries the full set of learned spherical harmonics (SH) into the existing importer.

OpenSplat starts from images with known camera poses, intrinsics and sparse 3D points. The [training CLI](../documentation/Splat-Workbench.md#training-jobs) can run structure from motion with PyCOLMAP before training. The desktop dialog takes a prepared project. An open splat is never used as training input.

```text
Prepared project → working copy → OpenSplat process → result.ply
                                                         ↓
                                       Convert project axes to RDF
                                                         ↓
                                       SDK import and preview checks
                                           ↙                     ↘
                           New RDF .ply file             Float32 HGS2 preview
                                                                  ↓
                                           Original → Optimize → Compare → Export
```

## What the user does

1. Choose **Create Gaussian Splat…** with or without a capture open. Start with **Project folder** and **Save PLY as…**. Show the version and whether the engine is included. Put **Locate OpenSplat…** under **Training engine** and expose it directly on detection failure. Suggest `<project>-opensplat.ply` outside the input tree. Require a new filename. Canceling setup leaves the document alone.
2. Show the detected project type, missing inputs, settings and estimated working space. Explain that training can occupy the GPU for a long time. **Start Training** freezes the settings and closes the modal. Editing a field, dropping a file or opening a render job never launches training.
3. Keep the current view interactive. Show the phase, elapsed time, backend, last reported iteration and loss, **Details** and **Cancel**. Keep the controls accessible even with the inspector hidden or no document open. While busy, disable training, opening or closing a document, optimization and export across menus, shortcuts and drag-and-drop.
4. On success, show the saved path, elapsed time, actual count and SH degree. Frame the trained capture as **Original**. Clear the previous **Optimized** version and reset the reduction settings. The existing [optimization and comparison workflow](OPTIMIZATION.md) and [render jobs](RENDER_JOBS.md) work on the result. **Export As…** creates a derivative and leaves OpenSplat's original PLY and iteration comment intact.
5. On cancellation or failure, keep the current capture, optimized result, selection, camera and recipe. Explain which step failed and how to retry. For GPU memory errors, suggest increasing **Image downscale**, lowering **Gaussian budget** or selecting the slower **CPU** mode. A retry always requires **Start Training**.

## Project input and working files

Follow OpenSplat's [project detection order](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/input_data.cpp#L14-L31). Display the selected layout before launch. If several markers exist, flag the ambiguity and let the user select which layout to stage. Include only that layout's inputs.

| Project | Required contents and checks |
| --- | --- |
| [Nerfstudio](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/nerfstudio.cpp) | `transforms.json` with `camera_model`, calibrated `frames`, image paths and a nonempty `ply_file_path` pointing to the colored sparse cloud. |
| [COLMAP](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/colmap.cpp) | `images/` plus matching `cameras`, `images` and `points3D` files in [binary or text format](https://colmap.github.io/format.html) at the root, under `sparse/0/` or under `sparse/`. The temporary binary model contains calibrated cameras, poses and colored seeds. The trainer ignores observation tracks, so staged records have empty tracks. |
| [OpenSfM](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/opensfm.cpp) | `reconstruction.json` and `image_list.txt` at the root or together under `opensfm/`, with images, shots, cameras and points. Warn when OpenSplat will use only the first reconstruction. |
| [OpenMVG](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/openmvg.cpp#L226-L252) | `sfm_data.json`, `colorized.ply` and images resolved from `root_path`. Rewrite the staged JSON's image root relative to the child's working directory. |

Start with self-contained folders. Resolve referenced paths against the appropriate metadata directory, check readability and preserve subdirectories. Reject paths escaping the selected tree, including through links. Rebase internal absolute references only in the temporary working copy. Report missing images, empty point sets and unsupported camera models by name where possible. OpenSplat performs the final reconstruction and image checks. Support extracted ODX data when it matches a listed layout. Direct archive extraction is deferred.

**Protect the input tree.** OpenSplat derives its [cache parent from the input path](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/opensplat.cpp#L78-L89) and [cleans up stale cache directories there](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/image_store.cpp#L14-L34). Setting `-o` alone leaves this behavior in place. Create a fresh [WorkDirectory](../src/work_directory.cpp) under the destination's parent, outside the input tree. Stage files in its `project/` subdirectory using copy-on-write clones where available and cancellable copies otherwise. Include matching masks when enabled. Use the temporary working directory as the child's working directory.

```text
destination/
  .splat-workbench-<unique>/       child working directory, owned by this job
    project/                    staged reconstruction, images and masks
    opensplat-cache-<pid>/      optional trainer spill files
    result.ply                  candidate output
  courtyard-opensplat.ply       appears only after publication
```

Check free space for staged inputs, both the raw and converted PLY and temporary HGS2 on their respective volumes. Warn that the image cache and actual Gaussian count can grow. Keep training data outside `assets_compiled/` and the application bundle. Release staged images and cache files after conversion. Only the preview's own temporary folder needs to live with the capture.

## Executable and settings

Use the [OpenSplat 1.2.2 command line at revision `2b90bb4`](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/opensplat.cpp#L22-L113) as the reference. Resolve the session's explicit selection, then an absolute `VIEWER_OPENSPLAT` override, the included engine relative to the application, and finally `opensplat` or `opensplat.exe` on `PATH`. Lightweight builds may specify `VIEWER_OPENSPLAT_DEFAULT` as a final absolute fallback. Skip relative search entries and the project directory. Show an invalid explicit path instead of silently choosing another executable.

Probe `--version` and `--help` off the UI thread with a timeout of 30 seconds per probe for the included engine and 10 seconds for external executables. Accept a git suffix in the version. Check the flags required by the selected settings, since builds can differ. Report missing libraries, unavailable options and launch errors in the training dialog. Ordinary viewer startup and use must work without the tool.

| Control | Viewer default | Mapping and validation |
| --- | --- | --- |
| Iterations | 30,000 | `-n` with a positive integer in the trainer's signed 32-bit range. Offer 2,000 for a quick check. |
| Image downscale | 1 | `-d` with 1, 2 or 4. A factor of 2 halves both image dimensions. |
| Maximum SH degree | 3 | `--sh-degree` with 1, 2 or 3. Short runs can leave higher bands unused. SH0 remains available in Optimize. |
| Gaussian budget | 1,000,000 | `--max-gaussians` with a positive value up to the selected degree's import limit below. Warn if the initial point count already exceeds the budget. |
| Device | Auto | Omit the device flag. **CPU** adds `--cpu`. Display the backend the trainer actually reports. |
| Coordinates | Preserve project coordinates | **Center and rescale** adds `--center`. This changes saved positions and scales. Framing the viewport never changes them. |
| Use image masks | On | Preserve [automatic mask discovery](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/input_data.cpp#L43-L62). Off adds `--no-masks`. |

The default invocation below runs inside the temporary working directory. Always specify a lowercase `.ply` destination. Leave periodic saves off. The application passes validated arguments directly, without a shell or a free-form options field.

```sh
opensplat project -o result.ply -n 30000 -d 1 --sh-degree 3 --max-gaussians 1000000
```

The [CMake integration](../cmake/OpenSplat.cmake) uses a separate build tree for the trainer. The viewer stays C++14 and uses Direct3D 11 on Windows or Metal on macOS. On Windows, LibTorch, OpenCV and CUDA stay beside the trainer in `tools/opensplat/`. The lightweight build works offline with just the [HARFANG packages](INTEGRATION_SDK.md).

On Apple Silicon, [CMake](../cmake/OpenSplatMac.cmake) builds OpenSplat and the `gsplat_metal` target with the pinned arm64 LibTorch 2.10.0 and static OpenCV 4.11. The helper is a background app inside `Contents/Helpers/OpenSplat.app`. Its own `Contents/MacOS/opensplat` loads libraries from `Contents/Frameworks` and resolves `Contents/Resources/default.metallib` via [NSBundle](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/rasterizer/gsplat-metal/gsplat_metal.mm#L60-L76). The [staging script](../cmake/StageOpenSplatMac.cmake) removes absolute build paths from the copied libraries, redirects OpenMP to the helper's own copy, checks dependencies and applies an ad hoc signature. The full Apple Silicon build targets macOS 14+ because the pinned OpenMP binary requires it.

To build offline, set `VIEWER_OPENSPLAT_SOURCE_DIR` to a checkout of the pinned revision and `VIEWER_OPENSPLAT_DOWNLOAD_DIR` to a populated cache. The Mac cache contains `libtorch-macos-arm64-2.10.0.zip`, `libtorch-2.10.0-LICENSE.txt`, `OpenMP-LICENSE.txt` and `opencv-4.11.0.tar.gz`.

### Licensing and distribution

The [viewer](../LICENSE) uses GPLv3 and [OpenSplat](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/LICENSE.txt) uses AGPLv3. They communicate through command-line arguments, logs and project/PLY files. Sections 5 and 13 address independent programs shipped together and GPLv3/AGPLv3 combinations respectively.

The full build is for local use. It stages upstream notices under `licenses/OpenSplat/`. Before publishing binaries, provide the corresponding sources and build scripts for the covered versions under section 6, check third-party notices and verify redistribution rights for each bundled library. For Windows, review the [CUDA 13.0 agreement and component list](https://docs.nvidia.com/cuda/archive/13.0.0/eula/index.html) and the [cuDNN 9.12 agreement](https://docs.nvidia.com/deeplearning/cudnn/backend/v9.12.0/reference/eula.html) separately, including their restrictions on open source licensing. The install step alone does not establish redistribution rights.

## Execution and cancellation

Show **Checking project → Preparing files → Preprocessing images → Training → Verifying PLY → Preparing preview → Saving**. Skip phases the trainer does not report. Use indeterminate progress outside phases with a known total. **Details** shows the resolved executable, version, effective settings, exit status when known and recent diagnostics.

- Add a training action in [the UI](../src/ui.h) and handle `hg::OpenFolderDialog`, `hg::OpenFileDialog` and `hg::SaveFileDialog` in [main.cpp](../src/main.cpp). Add `Operation::training` and a dedicated immutable training request to [Document](../src/document.cpp). Allow training without `original`. Give the worker an explicit training branch so it cannot fall through to reduction.
- Isolate probing, argument construction, subprocess management and log parsing in a proposed `src/opensplat.cpp` module in `viewer_core`. Follow [the reducer](../src/reducer.cpp) for child ownership. Use `posix_spawn` with child-specific file actions on macOS and `CreateProcessW` with correct argument quoting and explicit inherited handles on Windows. Leave the viewer's working directory unchanged. Test non-ASCII paths inside the project as well as the executable and destination.
- Drain stdout and stderr concurrently, including while minimized. Bound partial lines and keep the latest 64 KiB of diagnostics. Send thread-safe progress snapshots to ImGui. Recognize `Using MPS`, `Using CUDA`, `Using CPU`, `Preprocessing images 20/20` and lines such as `Step 500: 0.081 [25%]`. Compute training progress from the iteration and requested total. Unknown or sparse logs leave elapsed time and cancellation available. The process may still be writing after 100%.
- **Cancel** and application shutdown stop further work, terminate the owned child, escalate if needed, drain and close pipes, reap the child and join workers before releasing files. Check cancellation between non-interruptible SDK calls and again before publication. Keep the job busy through cleanup. A canceled run never becomes a success because its child happened to exit with code zero.

## Verify, save and open

1. Require a normal exit with code zero and a new, nonempty regular `result.ply` in the temporary working directory. Ignore filenames printed in logs. The upstream [PLY writer](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/model.cpp#L661-L747) can report completion without checking stream errors. A success message alone cannot establish file integrity.
2. Validate the OpenSplat header, SH degree, vertex count and byte length. Stream packed rows into a private file with [`convert_training_ply`](../src/training_files.cpp). The SDK's `ConvertGaussianSplatToPLYFrame` rotates positions, normals, WXYZ orientations and channel-major SH by 180 degrees about X. Keep the header, DC, log scales and logit opacity. The resulting PLY uses RDF. [`read_splats`](../src/splat_io.cpp) reverses the transformation for the preview and calibrated views. This keeps cameras and model in the same project frame.
3. Reuse the opening path to encode a separate `preview.hgs` with `write_hgs(data, path, false)`. Check [`Capture::prepare`](../src/capture.cpp), bounds, count and SH degree. Keep its backing folder alive for lazy reads. Release CPU data before installing the scene.
4. On the main thread, `Document::poll` checks cancellation and uses [`publish`](../src/work_directory.cpp) to move the converted PLY to the chosen path without replacement. Only then attach the prepared capture, set `path` and `source_bytes` from the saved PLY and report `Operation::opening`. Recovery retains the same RDF file, including for results too large to preview.

### Import limits and recovery

OpenSplat defaults to five million Gaussians. Its [densification budget](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/model.cpp#L452-L474) can be exceeded. Always check the actual output. The current SDK accepts at most 1 GiB of PLY input, 2,097,152 retained splats and 512 MiB of expanded data. For degree `d`, the canonical footprint per splat is `64 + 16 × d × (d + 2)` bytes.

| Degree | Higher-order PLY floats | PLY bytes per vertex | Expanded bytes per splat | Maximum full import |
| --- | ---: | ---: | ---: | ---: |
| SH1 | 9 | 104 | 112 | 2,097,152 |
| SH2 | 24 | 164 | 192 | 2,097,152 |
| SH3 | 45 | 248 | 304 | 1,766,022 |

If a complete output exceeds the requested budget but fits the SDK, report the actual count and let the user reduce it explicitly. Never silently sample or drop SH bands. If a size limit prevents import, check the header and exact payload length with overflow-safe arithmetic. Offer **Save Unverified PLY As…** only for a structurally complete file, with a warning that the viewer could not validate its contents. Leave the active document unchanged.

If verification succeeded but preview creation or publication failed, retain the verified PLY and offer **Save As…** without retraining. Keep recoverable output until saved or explicitly discarded, including on quit. A retry across volumes must stage and verify a copy next to the new destination before exclusive publication. Discard partial files, malformed output and failed or canceled runs. Never remove a file belonging to another job.

## Delivery and acceptance

| Stage | Checks required |
| --- | --- |
| 1 · Process and input tests | Use a fake executable in CTest to record arguments and working directory, simulate incompatible flags, emit split lines and large stderr output, hang and exit unsuccessfully. Check every project layout, missing points, photographs alone, masks and ambiguous roots. Ordinary tests require neither OpenSplat nor a GPU. |
| 2 · Document and UI tests | Start empty, then with an optimized Houseplant open. Verify replacement only on success. Exercise cancellation during staging, training and import, window close, exit zero with no file, truncation, non-finite attributes, oversized output, full disk and a destination created during training. Check source and existing destination bytes, child cleanup and retry. |
| 3 · Real training | On each target platform run the quick check below on a small known reconstruction. Record trainer version, device, elapsed time, peak memory, count, SH and PLY size. Test paths with spaces and accents, failure to allocate GPU memory and a CPU run. Confirm a read-only project and its parent stay unchanged. |
| 4 · Viewer regression | Reopen the saved PLY after restarting without OpenSplat. Compare fixed views, asymmetric landmarks, colors and bounds against a direct open of the trainer output. Optimize, compare with **C**, export HGS2 and PLY, then reopen both. Verify the original PLY is byte-identical to the trainer output. |

**Integrated check** · CTest runs `training` with a fake trainer and no GPU requirement. Build the optional `train_smoke` target with tests enabled to exercise the same document worker with real data. Use `-` for automatic engine detection or pass an absolute path to the executable, followed by absolute paths to the project and a new PLY. For the macOS command-line test outside the app, pass the helper path explicitly. Full builds exercise the relocated viewer with a system-only `PATH` and run [two training iterations](../tests/bundled_training.py) with Python 3 on synthetic COLMAP data. Append `full` for the defaults or `cpu` for a three-step CPU test. Without either argument it runs the quick preset. This developer executable is excluded from installation.

**Manual quick check.** In a fresh directory, place a copy of a prepared reconstruction in `project/`, for example the extracted Banana dataset from the [upstream run instructions](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/README.md#run). Set `VIEWER_OPENSPLAT` and `viewer` to absolute executable paths. This exercises file exchange independently of the UI.

```sh
"$VIEWER_OPENSPLAT" project -o result.ply -n 2000 -d 2 --sh-degree 1 --max-gaussians 250000 &&
"$viewer" --render - <<'JSON'
{"input":"result.ply","output_dir":"inspection","width":960,"height":720,
 "shots":[{"name":"front"},{"name":"side","camera":{"yaw":60,"pitch":10}},
          {"name":"energy","mode":"sh"}]}
JSON
```

Check `capture.splats > 0`, `capture.sh_degree == 1` and zero `blank_frames` in each output. Inspect the PNGs and reuse the [recorded camera and clip range](CODEX_SNAPSHOTS.md) for comparisons. Different training backends can produce different counts and images.

**Windows x64 validation, December 20, 2026** · OpenSplat 1.2.2 (2b90bb4), LibTorch 2.10.0 cu130, OpenCV 4.11, RTX 4060, CUDA 13.0, Direct3D 11. The COLMAP text reconstruction supplied 270 training views at 1024 × 768 and 16,547 sparse points. The 30 validation views were excluded. The viewer worker produced 25,734 SH3 splats in a 6,383,612-byte PLY in 406 seconds at the defaults. The original file retained its iteration comment. The quick preset took 13.8 seconds and produced 16,547 SH1 splats. A three-iteration CPU smoke test also passed. A separate 30,000-iteration reference run from a pycolmap binary conversion averaged 92% whole-GPU utilization in 118 samples, with 2,588 MiB peak total GPU memory observed. These measurements include desktop use.

The desktop COLMAP preview uses the input model's first pose and vertical field of view when project coordinates are preserved. The image X axis is corrected in the interactive projection. JSON cameras keep project coordinates and the SDK converts the RDF model on load. `--colmap-view <project>` restores this framing for an existing file without invoking OpenSplat. This does not read `--output-cameras`.

**macOS** · The 0.4.0 Metal viewer rendered synthetic PLY files matching the upstream layout at SH1, SH2 and SH3. All nine front, side and SH energy images were nonblank. A one-byte truncation failed without publishing an output directory. Real MPS and macOS CPU training remain unverified.

**Later extensions** · Evaluate intermediate previews from completed `--save-every` files, resuming from an original [OpenSplat checkpoint](https://github.com/WebODM/OpenSplat/blob/2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4/model.cpp#L874-L912), and viewing poses from `--output-cameras`. A viewer PLY export omits the iteration metadata needed for resume. Camera conversion needs a separate check of axes, intrinsics and scale before using those poses in render jobs.
