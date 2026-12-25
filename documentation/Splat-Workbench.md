# Splat Workbench for AI agents

Splat Workbench 1.0.0 · Render format 1 · Training format 1 · [Illustrated guide for 0.4.0](https://github.com/astrofra/splat-workbench/blob/main/documentation/Splat-Workbench.pdf)

Use this guide with Codex, Claude Code or another agent that can run commands and inspect images. In a checkout, the companion PDF is beside this file in `documentation/`.

In the interactive viewer, **View → Orbit mode** offers **Trackball** for free rotation and **Turntable (Y up)** or **Turntable (Z up)** for a level horizon. In Trackball mode, move the pointer near the rim to reveal the guide circle. Double-click in the 3D view or press **R** to reset the camera without switching modes. These controls affect navigation only. They leave model coordinates and offline renders unchanged.

### Gaussian PLY coordinates

Workbench reads and writes Gaussian PLY files in right/down/forward (RDF) coordinates. Project cameras, render jobs, bounding boxes and HGS2 previews keep their project frame. For a right/up/back (RUB) project, the PLY position is `(x, -y, -z)`. Workbench rotates each Gaussian's orientation and directional colour with it. There is no automatic gravity estimation for reconstructions with arbitrary world axes.

The `inspect` job reports the PLY convention in `ply_coordinate_system`. Training and evaluation report `"RDF"` when the final model is a PLY. All PLY outputs including optimized models and background layers use this convention. Supply the original COLMAP cameras unchanged for evaluation and `--colmap-view`. Older exports with raw project axes require conversion or a fresh training run.

### Commands

| Task | Command | Start here |
| --- | --- | --- |
| Inspect an existing capture or compare viewpoints | `--render` | [First PNGs](#get-a-first-view) · [Diagnostics](#choose-a-diagnostic) · [Close-ups](#reframe-or-compare) |
| Produce a numbered PNG sequence or an offline H.264 video | `--render` | [Motion example](#render-motion) |
| Check a calibrated project and the OpenSplat installation | `--train` with `inspect` | [Training jobs](#training-jobs) · [Windows, macOS and Python](#first-run) |
| Recover cameras from photos or train a Gaussian PLY | `--train` with `prepare` or `train` | [Raw images](#raw-images) · [Training and processing](#training-and-processing) |
| Reduce or export a model, add a sphere or score calibrated views | `--train` with `evaluate` | [Job contract](#job-contract) · [Background](#compare-a-spherical-background) · [Quality](#quality-and-decisions) |

Run one job per process. Parse stdout as a single JSON object and keep stderr separate. For a file job, relative paths start in the JSON file's directory. For stdin and inline JSON, they start in the working directory. All paths refer to the machine running the viewer. Use UTF-8 and a JSON serializer for paths with spaces, quotes or non-ASCII characters.

**Keep the two formats separate.** A render job takes `input`, `output_dir` and `shots`. Its optional `background` is an RGB triple and `version` is a response field. A training job takes `images` or `project`. It accepts `"version": 1` and its `background` object describes a sphere. Both reject unknown keys. Check the [render exit codes](#read-the-response) or [training exit codes](#supervision-and-exit-codes) before using any output.

## Rendering jobs

The viewer loads one capture, renders the requested shots without the interface, writes a manifest and exits. Use the [command and job reference](#command-and-job-reference) for input formats, dimensions and camera settings.

### Get a first view

Run from the viewer repository root. For a standalone macOS install, set `viewer` to the executable inside your app bundle and run from a writable directory. Use `"$viewer" --render-example` to check CLI support without a GPU. Rendering needs an active graphics session. PNGs need no FFmpeg.

The following job works as written with the bundled sample. **For a user capture, replace `@houseplant` with its absolute path** and serialize the job with a JSON library. Leave `camera` and `clip` unset for the first view so the viewer fits the capture.

```sh
viewer="$PWD/dist/dev/Splat Workbench.app/Contents/MacOS/Splat Workbench"
mkdir -p out
work="$(mktemp -d "$PWD/out/inspect.XXXXXX")"
cat > "$work/job.json" <<'JSON'
{
  "input": "@houseplant",
  "output_dir": "images",
  "width": 960, "height": 720,
  "shots": [
    {"name": "front"},
    {"name": "side", "camera": {"yaw": 80, "pitch": 12}},
    {"name": "depth", "mode": "depth"},
    {"name": "size", "mode": "size"}
  ]
}
JSON
"$viewer" --render "$work/job.json"
```

Keep the returned absolute `manifest` path. If your next command runs in a fresh shell, restore `viewer` and set `work` to the directory containing `job.json`, one level above `images/`. The sample should produce four PNGs with zero blank frames.

### Read the response

Parse stdout as one JSON object. Keep stderr separate. Check the process exit code before reading any output files.

| Exit | Meaning | Next action |
| --- | --- | --- |
| 0 | `ok: true` | Check `input`, `capture.splats`, `capture.sh_degree` and `outputs[]`. Open the PNGs at the returned paths. |
| 1 | Runtime failure | Read `error` and stderr. Check the source, destination parent, GPU session and, for video, FFmpeg. |
| 2 | Invalid job or arguments | Correct the field or flag named in `error`. Unknown fields are rejected. |

1. Match outputs by `name`. Each has `type`, `mode`, `path`, `frames` and `blank_frames`. For a sequence, `path` is a pattern. Read individual PNG paths from the manifest.
2. Load the JSON file at `manifest`. For the first front view, read `frames.front[0]`. Each frame records `eye`, `target`, `fov`, `clip`, `foreground_pixels` and `bounds_px`. Bounds are `[left, top, right, bottom]` in pixels from the top left, with right and bottom excluded.
3. If `blank_frames` is positive, find frames with null bounds. Check for low contrast, a bad camera or clipping. Retry with automatic framing in a fresh directory. A successful exit alone cannot establish visual quality.
4. Inspect the actual color images before drawing conclusions. Report the shot, frame and region behind each finding. Include the relevant output paths and manifest. If you cannot open the images, report only the measured data.

### Choose a diagnostic

Compare modes at the **same camera and clipping range**. In the first job, depth and size match the front view.

| `mode` | What to inspect |
| --- | --- |
| `color` | Default view. Look for holes, detached splats, blurred edges and missing detail. |
| `base` | Base color only. Compare with `color` to isolate view-dependent shading. |
| `depth` | Near centers are yellow, distant centers violet. Blending prevents exact depth measurements. |
| `sh` | Strength of directional spherical harmonics. Yellow means high energy. SH0 captures such as Houseplant have none. |
| `size` | Larger projected splats tend toward yellow. Check those regions for softness in `color`. |
| `points` | Reduced point preview for checking spatial distribution. |

### Reframe or compare

For a closer look, choose a pixel in the original PNG, counting from (0, 0) at the top left. Convert coordinates back to full resolution if your preview was scaled. This example targets the pot rim in the sample's side view. The repository's [Python helper](https://github.com/astrofra/splat-workbench/blob/main/examples/refocus.py) writes a new job and keeps the camera eye fixed. Add `--frame N` to select a sequence or video frame.

```sh
python3 examples/refocus.py "$work/images/manifest.json" side 489 473 "$work/detail" --fov 22 > "$work/detail.json"
"$viewer" --render "$work/detail.json"
```

To replay an ordinary perspective view or compare two files, copy only `eye`, `target` and `fov` from the chosen manifest frame into the next job's `camera`. Put `clip` at the job level. Match width, height, background and mode. Remove any shot-level camera overrides. For a centered close-up, reduce `fov` while keeping the same eye and target.

For **calibrated views** from [quality checks](#quality-and-decisions), reuse the saved `render.json` with a fresh `output_dir`. Keep the shot's `eye`, `target`, `up`, `flip_x` and `intrinsics`. A pinhole camera uses normalized `[fx/width, fy/height, cx/width, cy/height]` with a top-left origin in place of `fov`. Change only `input` and `output_dir` to compare models in the same project coordinates.

### Command and job reference

| Invocation | Path resolution |
| --- | --- |
| `--render job.json` | Relative to the job file's directory. |
| `--render -` | Read one UTF-8 JSON object from stdin. Paths use the working directory. |
| `--render-json '<json>'` | Pass the same object as one argument. Paths use the working directory. |
| `--render-example` | Print a sample job and exit without starting the GPU. |

- Required fields are `input`, `output_dir` and `shots`. Input accepts native HGS2, binary Gaussian PLY, SPLAT, supported SPZ or `@houseplant`. The output parent must exist. The output directory must be new. Omit `version` from render jobs.
- Give each of 1–128 shots a unique, case-insensitive `name` matching `[A-Za-z0-9_-]{1,64}`. Avoid Windows device names. Default output is a single `<name>.png`.
- Dimensions default to 1280 × 720, with 16–8192 pixels per axis. The optional `background` is an RGB triple in [0, 1].
- Orbit with `yaw`, `pitch` (−89° to 89°) and either positive `zoom` or `distance`. Alternatively, use `eye` and `target` triples with Y up. Vertical `fov` is 5–150 degrees. A shot's camera replaces the shared pose. Set `clip` to `[near, far]` with `0 < near < far` only when the range is known.

### Render motion

Save this object as `$work/motion.json` and run `"$viewer" --render "$work/motion.json"`. Under `$work/motion/` it produces three numbered PNGs starting at `views/000000.png` and a two-second silent `orbit.mp4`. Remove the video shot to run without FFmpeg.

```json
{
  "input": "@houseplant",
  "output_dir": "motion",
  "width": 960, "height": 540, "fps": 24,
  "shots": [
    {"name": "views", "type": "sequence", "frames": 3,
     "camera": [{"frame": 0, "yaw": -30}, {"frame": 2, "yaw": 30}]},
    {"name": "orbit", "type": "video", "frames": 48,
     "camera": [{"frame": 0, "yaw": 0}, {"frame": 47, "yaw": 360}]}
  ]
}
```

Use increasing keyframes from 0 through `frames - 1` with one camera model. Yaw is unwrapped. The job limit is 100,000 frames at 1–120 fps. Video requires even dimensions and FFmpeg with libx264 on `PATH` or an absolute executable path in `VIEWER_FFMPEG`. Verify the frame count and duration before delivery.

For more detail, see the [full render contract](https://github.com/astrofra/splat-workbench/blob/main/specifications/RENDER_JOBS.md), [supported file variants](https://github.com/astrofra/splat-workbench/blob/main/specifications/ROADMAP.md#file-formats-in-version-10), [build guide](https://github.com/astrofra/splat-workbench/blob/main/specifications/GUIDE.md#build-on-macos) and [desktop controls](https://github.com/astrofra/splat-workbench/blob/main/specifications/GUIDE.md#controls).

## Training jobs

The `--train` command can inspect a reconstruction, prepare a project from photos, train with OpenSplat or process an existing model. Choose a [mode](#job-contract) before starting a run. In the desktop app, **File > Create Gaussian Splat…** takes a prepared project. Use the CLI for raw images and automated quality checks.

| Operation | Requirements |
| --- | --- |
| `inspect`, `evaluate` on an existing project | The viewer can run these modes without OpenSplat. A model for `evaluate` must use the project's coordinates. |
| `images` input | Python with [PyCOLMAP](#raw-images) for reconstruction. Skip this step when poses and sparse points are available. |
| `train` | Full builds include OpenSplat with MPS on Apple Silicon or CUDA on Windows. A lightweight build can use an absolute path in `VIEWER_OPENSPLAT`. |
| `quality` or `background` | Undistorted COLMAP cameras. Quality rendering also needs a working Direct3D 11 or Metal session and uses a hidden window. |

### First run

Use `--train-example` to print a sample job and `--train-schema` to get the contract for the installed viewer. Use `--train job.json` for a file, `--train -` for JSON on stdin or `--train-json` with a single JSON argument. The schema and the two sample jobs live in `examples/` in the repository. Installed copies are in `training/` beside the Windows executable or `Contents/Resources/training/` inside the macOS app.

For a read-only check, save the following as `job.json` beside a calibrated project named `capture/`. Check `ok` for the project and `trainer.available` for OpenSplat. A missing trainer still allows evaluation of an existing model.

```json
{"mode": "inspect", "project": "capture"}
```

On Windows, run from the directory containing the installed viewer. Pipe stdout to a consumer so PowerShell waits for the GUI executable. Keep stderr separate.

```powershell
$viewer = ".\splat-workbench.exe"
& $viewer --train-example | Out-String
& $viewer --train-schema | Out-String | ConvertFrom-Json
$report = & $viewer --train C:\data\job.json 2> progress.log | Out-String | ConvertFrom-Json
$report.dataset
$report.trainer
```

On macOS, run from the folder containing the app bundle and your job file, or set both paths explicitly.

```sh
viewer="$PWD/Splat Workbench.app/Contents/MacOS/Splat Workbench"
"$viewer" --train-example
"$viewer" --train-schema
"$viewer" --train job.json > result.json 2> progress.log
```

For Python on either platform, set the `VIEWER` environment variable to the absolute path of the executable. Run from a writable folder containing your undistorted COLMAP project in `capture/`. The argument array preserves spaces and quotes. This example requires a GPU and a separate validation set.

```python
import json
import os
import subprocess
from pathlib import Path

viewer = os.environ["VIEWER"]

def submit(job):
    process = subprocess.run(
        [viewer, "--train", "-"],
        input=json.dumps(job).encode("utf-8"), stdout=subprocess.PIPE,
    )
    report = json.loads(process.stdout)
    if report["exit_code"] != process.returncode:
        raise RuntimeError("The process and the JSON report disagree")
    return report

project = str(Path("capture").resolve())
info = submit({"mode": "inspect", "project": project})
if not info["ok"]:
    raise SystemExit(info["error"])
if not info["trainer"]["available"]:
    raise SystemExit(info["trainer"]["error"])
if not info["dataset"]["validation_available"]:
    raise SystemExit("This job requires a validation subproject")

result = submit({
    "project": project, "output_dir": "capture-quick",
    "training": {"preset": "quick", "device": "gpu"},
    "quality": {"split": "validation", "width": 512, "views": 6}
})
if "quality" in result:
    quality = result["quality"]
    print(quality["frames"][quality["worst_view"]]["comparison"])
if not result["ok"]:
    raise SystemExit(f"{result['stage']}: {result['error']}")
print(result["model"])
```

### Job contract

The installed `train.schema.json` describes version 1. Supply exactly one of `images` and `project`. Omit `output_dir` for `inspect`. Every other mode needs a new output directory with an existing parent. Keep it outside the input tree, application bundle and compiled assets. The saved `job.json` records absolute paths. Change `output_dir` for a replay.

| Mode | Inputs | Result |
| --- | --- | --- |
| `inspect` | `project`, no output directory | Read-only checks, camera and seed counts, trainer availability, validation folder presence and a lower bound for the background radius on COLMAP projects. Check `trainer.available` separately from `ok`. The flag `dataset.validation_available` reports folder presence only. |
| `prepare` | `images`, optional `sfm` | Reusable undistorted COLMAP reconstruction in `project/`. |
| `train` (default) | `images` or `project`, optional `training` | OpenSplat training, verified `trained.ply`, optional processing and quality checks. |
| `evaluate` | `project` and `model` in the same coordinate system | Reuse a PLY, HGS2, SPLAT or SPZ without retraining. Optional processing and quality checks work as in train mode. |

For a fresh sequence, copy [`train-images.json`](https://github.com/astrofra/splat-workbench/blob/main/examples/train-images.json) beside `frames/`. If you already have camera poses and sparse points, reuse them. Copy [`train-project.json`](https://github.com/astrofra/splat-workbench/blob/main/examples/train-project.json) beside `capture/` or set `project` to your own folder. This example requests a GPU and held-out views in `capture/validation/`.

For COLMAP, use the project root containing `images/` and the text or binary reconstruction at the root, in `sparse/` or in `sparse/0/`. Optional `layout` accepts `auto`, `colmap`, `nerfstudio`, `opensfm` or `openmvg`. Calibrated quality checks and background creation require undistorted COLMAP views.

### Raw images

Use a flat folder of overlapping JPEG or PNG frames with zero-padded names. The viewer sorts names lexicographically. Camera translation, a mostly static scene and texture help reconstruction. A sequence with changing geometry or a stationary rotating camera may fail. When a renderer can supply poses and depth, keep them.

The CMake package includes the reconstruction script. Supply a Python environment with PyCOLMAP for `images` jobs. For example, on Windows, beside the installed executable, run the following commands once per installation.

```powershell
python -m venv tools/sfm-env
& .\tools\sfm-env\Scripts\python.exe -m pip install pycolmap==4.2.1
```

Alternatively, set `VIEWER_PYTHON` to the absolute path of an interpreter with PyCOLMAP installed. On macOS an external virtual environment keeps the signed app intact. The search order is the environment override, a local `sfm-env` under Windows `tools` or macOS `Contents/Helpers`, then `python.exe` or `python3` on PATH. The helper uses isolated Python. User site packages and `PYTHONPATH` are ignored.

To calibrate, train and validate in one run, save this job as `train-images.json` beside `frames/` and pass it to `--train`.

```json
{
  "version": 1, "mode": "train",
  "images": "frames",
  "output_dir": "sequence-quick",
  "sfm": {
    "matching": "sequential", "overlap": 10,
    "validation_stride": 10, "min_registered_fraction": 0.75
  },
  "training": {"preset": "quick", "device": "auto"},
  "quality": {"split": "validation", "views": 12, "width": 512}
}
```

- `stride` selects every Nth source image starting with the first. The default of 1 keeps all images. `matching` defaults to `sequential` with `overlap` 10. Try `exhaustive` on small, disconnected or unordered sequences. It compares all pairs.
- `shared_camera` defaults to true. For a known pinhole lens, supply `intrinsics` as `[fx, fy, cx, cy]` in original pixels. Otherwise PyCOLMAP estimates the lens. Defaults are 6 CPU threads and `max_image_size` 2048 for feature extraction. CUDA feature extraction and matching are selected when available in PyCOLMAP unless CPU is forced. The report distinguishes this device from the training backend.
- The largest reconstruction wins by registered image count and then sparse point count. `sfm` reports the number of reconstructions, rejected filenames, coverage and mean reprojection error. `min_registered_fraction` defaults to 0.5 of the sampled frames. A rejected reconstruction remains available for diagnosis.
- Optional `validation_stride` sets aside every Nth registered image in filename order after camera calibration. Those views contribute to structure from motion. OpenSplat and background estimation use only the remaining training frames. At least one validation and three training frames must remain. Without this option, raw projects have only training views. Reuse `report.project` for subsequent trials so that calibration and validation membership stay fixed.

To reconstruct cameras once without launching OpenSplat, use a separate `prepare` job. Then use the returned `project` as input to `train`. Remove `images` and `sfm` from subsequent jobs.

```json
{
  "mode": "prepare",
  "images": "frames",
  "output_dir": "calibrated",
  "sfm": {"matching": "sequential", "validation_stride": 10}
}
```

### Training and processing

The default `full` preset uses 30,000 iterations, original resolution, SH3 and a 1,000,000 Gaussian budget. `quick` uses 2,000 iterations, half resolution, SH1 and 250,000. Override `iterations`, `downscale` (1, 2 or 4), `sh_degree` (1–3) and `max_gaussians` independently within the importer budget. `use_masks` defaults to true. Keep `center` false for calibrated checks or a sphere.

The default `device` is `auto`. Use `gpu` to require CUDA or MPS, `cuda` or `mps` to require one backend, or `cpu` to force CPU training. The viewer reads the actual backend from the trainer log and stops when a mismatch is detected. Inspect `training.backend`, elapsed seconds, reported steps, loss and final count. Loss alone does not measure rendered quality.

An optional `optimization` object accepts `method` (`merge` using GaussSimplify or `uniform`), `max_splats`, a lower or equal `sh_degree` and `quantized` (default true for the optimization step). The result is `optimized.ply`. Background addition follows optimization and increases the final count. `export_hgs: true` also writes a float32 `preview.hgs` of the final model. The report's `model` is the final capture used for quality checks. Keep `trained.ply` for future trials.

For example, after running `train-images.json`, save this job next to it. It compares a 50,000-splat candidate against the same validation images without calling OpenSplat. Change `max_splats` and `output_dir` to try another budget. Keep the original `model` as the starting point.

```json
{
  "mode": "evaluate",
  "project": "sequence-quick/project",
  "model": "sequence-quick/trained.ply",
  "output_dir": "sequence-50k",
  "optimization": {
    "method": "merge", "max_splats": 50000,
    "sh_degree": 1, "quantized": true
  },
  "export_hgs": true,
  "quality": {"split": "validation", "width": 512, "views": 12}
}
```

### Compare a spherical background

Run `train-project.json` without a `background` to establish a baseline. Save the following job beside it. Replace the example radius of 50 with a value that fits your scene. For each trial, reuse the original `trained.ply` and the same quality settings, then choose a new `output_dir`.

```json
{
  "mode": "evaluate",
  "project": "capture",
  "model": "capture-full/trained.ply",
  "output_dir": "capture-sphere-50",
  "background": {"radius": 50, "count": 16384, "views": 96, "opacity": 0.95},
  "quality": {"split": "validation", "views": 30, "width": 512,
              "min_psnr_db": 25, "min_ssim": 0.85, "max_blank_views": 0}
}
```

- The required radius is in project units. The optional `center` is a world-space XYZ triple, defaulting to the sparse point centroid. For the default center, start above the `dataset.minimum_background_radius` returned by `inspect`. A custom center changes the required radius. The preflight checks training cameras, validation cameras used by the job and up to 100,000 sparse seeds. Check the trained bounds too. A larger radius reduces parallax but extreme sizes can affect clipping and precision.
- The layer contains flat, tangent SH0 Gaussians distributed over a sphere. The default count is 16,384. Up to 96 training images contribute by default. A mask projected from the seeds suppresses foreground, and each color channel uses a median across visible samples. Unseen directions use colors from nearby observed sectors. Check `background.coverage`, `measured` and `extrapolated`. Thin foreground, reflections or a moving sky can bias this estimate.
- `background.ply` contains the layer alone and `composite.ply` includes the source model. The sphere stays fixed in world coordinates and approximates infinity from inside it. Existing opaque backgrounds may hide it. To inspect the result from inside the sphere, run `"$viewer" capture-sphere-50/composite.ply --colmap-view capture` from the job folder. This opens the first calibrated camera in the desktop app. **View > First training camera** restores it. Auto-framing the entire capture places the camera outside the shell.

### Quality and decisions

Request `quality` to render the final capture at calibrated poses. `split: "auto"` prefers a COLMAP `validation/` subproject with its own image folder, cameras and poses, otherwise it reports `training`. Use `validation` explicitly to require held-out images. For externally supplied projects, keep the reference and training images disjoint. Scores on training frames measure fit only.

The viewer selects up to `views` evenly spaced records (default 30, maximum 128). All reference views must share an aspect ratio. Width defaults to the first reference width and height is derived from it. Comparisons use the full 8-bit RGB image, including the background. Keep the same split, view count, resolution and renderer when comparing trials.

| Report field | Meaning |
| --- | --- |
| `quality.mean_psnr_db` | Mean per-view PSNR in dB using RGB mean squared error and peak 255. Identical images score 120 dB. |
| `quality.mean_ssim` | Mean per-view SSIM, averaged over RGB channels and non-overlapping 8×8 windows including partial edge blocks. Population moments, constants 6.5025 and 58.5225. |
| `quality.frames[i]` | Reference, render, comparison PNG, PSNR, SSIM, mean absolute error in 8-bit units and blank-frame flag. |
| `quality.worst_view` | Zero-based index of the lowest PSNR. Inspect that comparison first. The three panels show reference, render and absolute error amplified 4×. |
| `quality.passed` | Mean PSNR and SSIM meet their minima, and the number of blank frames is at most `max_blank_views`. By default only blank views cause rejection. |

Set `min_psnr_db` and `min_ssim` from an accepted baseline for the same scene. The values of 25 dB and 0.85 above are examples. Review fine detail and the worst frames before selecting a candidate. Open the comparison PNG for the worst view and report the region that changed. Use `quality.render_job` to find `render.json` and [replay the calibrated views](#reframe-or-compare) with `--render`. Set `input` to `background.ply` to inspect the layer alone from the same cameras.

### Supervision and exit codes

Read the final JSON result from stdout. Stream stderr for progress and diagnostic messages. For machine parsing, tail `events.jsonl` in the output directory. It records phases, elapsed seconds, backend, image progress, iterations and loss when available. `manifest.json` contains the final result after the job exits, including failures once the output directory exists. A parse failure may only have stdout. The directory can also contain `sfm.log`, the last 64 KiB of trainer output in `trainer.log`, `renders/manifest.json` and comparison PNGs.

To cancel, create a file named `cancel` in the current output directory or send SIGINT where available. The optional `timeout_seconds` limit applies to the whole job. Zero disables it. Cancellation is cooperative. Wait for the process to exit before inspecting final artifacts.

| Code | Decision |
| --- | --- |
| 0 | Completed. Read `model`, `project` or the inspection report. |
| 1 | Runtime or input data error. Inspect `stage`, `error` and logs. |
| 2 | Invalid job or parameters. Correct the request. |
| 3 | Reconstruction coverage, requested device or quality threshold failed. Inspect available artifacts before retrying. |
| 4 | Canceled or timed out. Use a fresh directory for a new job. |
