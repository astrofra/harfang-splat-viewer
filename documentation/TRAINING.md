# Training jobs for Codex, Claude and other agents

Run one job per process. All paths refer to the machine running the viewer. Use the full build for bundled OpenSplat. A lightweight build can use an absolute `VIEWER_OPENSPLAT` override. Only raw image jobs need Python and PyCOLMAP. Quality rendering needs a working Direct3D 11 or Metal session and uses a hidden window.

## First run

On Windows, run from the directory containing the installed viewer. Pipe stdout to a consumer so PowerShell waits for the GUI executable. Keep stderr separate.

```powershell
$viewer = ".\harfang-splat-viewer.exe"
& $viewer --train-example | Out-String
& $viewer --train-schema | Out-String | ConvertFrom-Json
$report = & $viewer --train C:\data\job.json 2> progress.log | Out-String | ConvertFrom-Json
$report.quality
```

On macOS, use the executable inside the app bundle.

```sh
viewer="HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer"
"$viewer" --train job.json > result.json 2> progress.log
```

The following Python pattern works on both platforms. Set `viewer` to the absolute path of the executable. Use `--train -` for JSON on stdin or `--train-json` with a single JSON argument. Use an argument array to preserve Unicode, spaces and quotes.

```python
import json
import subprocess
from pathlib import Path

def submit(viewer, job):
    process = subprocess.run(
        [str(viewer), "--train", "-"],
        input=json.dumps(job).encode("utf-8"), stdout=subprocess.PIPE,
    )
    report = json.loads(process.stdout)
    assert report["exit_code"] == process.returncode
    return report

project = str(Path("output-saari-gsplat_OK").resolve())
info = submit(viewer, {"mode": "inspect", "project": project})
if info["ok"] and info["trainer"]["available"] and info["dataset"]["validation_available"]:
    result = submit(viewer, {
        "project": project, "output_dir": "saari-quick",
        "training": {"preset": "quick", "device": "gpu"},
        "quality": {"split": "validation", "width": 512, "views": 6}
    })
    if "quality" in result:
        quality = result["quality"]
        print(quality["frames"][quality["worst_view"]]["comparison"])
    if not result["ok"]:
        print(result["stage"], result["error"])
```

## Job contract

The installed `train.schema.json` describes version 1. Unknown keys fail. File jobs resolve paths from the JSON file's directory. Stdin and inline jobs use the current working directory. Supply exactly one of `images` and `project`. Each output directory must be new, outside the input tree, with an existing parent. Give each trial its own name. The saved `job.json` records absolute paths. Change `output_dir` for a replay.

| Mode | Inputs | Result |
| --- | --- | --- |
| `inspect` | `project`, no output directory | Read-only checks, camera and seed counts, trainer availability, validation folder presence and a lower bound for the background radius on COLMAP projects. Check `trainer.available` separately from `ok`. |
| `prepare` | `images`, optional `sfm` | Reusable undistorted COLMAP reconstruction in `project/`. |
| `train` (default) | `images` or `project`, optional `training` | OpenSplat training, verified `trained.ply`, optional processing and quality checks. |
| `evaluate` | `project` and `model` in the same coordinate system | Reuse a PLY, HGS2, SPLAT or SPZ without retraining. Optional processing and quality checks work as in train mode. |

For a fresh sequence, start with `train-images.json`. For Saari, copy `train-saari.json` next to the `output-saari-gsplat_OK` directory. The supplied poses and sparse points are preferable to solving the cameras again. Use the project root containing `images/` and the model. Optional `layout` accepts `auto`, `colmap`, `nerfstudio`, `opensfm` or `openmvg`. Calibrated quality checks and background creation require undistorted COLMAP views.

## Raw images

Use a flat folder of overlapping JPEG or PNG frames with zero-padded names. The viewer sorts names lexicographically. Camera translation, a mostly static scene and texture help reconstruction. A sequence with changing geometry or a stationary rotating camera may fail. When a renderer can supply poses and depth, keep them.

The CMake package includes the reconstruction script. Supply a Python environment with PyCOLMAP for `images` jobs. For example, on Windows, beside the installed executable, run the following commands once per installation.

```powershell
python -m venv tools/sfm-env
& .\tools\sfm-env\Scripts\python.exe -m pip install pycolmap==4.2.1
```

Alternatively, set `VIEWER_PYTHON` to the absolute path of an interpreter with PyCOLMAP installed. On macOS an external virtual environment keeps the signed app intact. The search order is the environment override, a local `sfm-env` under Windows `tools` or macOS `Contents/Helpers`, then `python.exe` or `python3` on PATH. The helper uses isolated Python. User site packages and `PYTHONPATH` are ignored.

```json
{
  "images": "frames",
  "output_dir": "run-01",
  "sfm": {
    "matching": "sequential", "overlap": 10, "stride": 1,
    "validation_stride": 10, "min_registered_fraction": 0.75
  },
  "training": {"preset": "quick", "device": "gpu"},
  "quality": {"split": "validation", "views": 12, "width": 512}
}
```

- `stride` selects every Nth source image starting with the first. `matching` defaults to `sequential` with `overlap` 10. Try `exhaustive` on small, disconnected or unordered sequences. It compares all pairs.
- `shared_camera` defaults to true. For a known pinhole lens, supply `intrinsics` as `[fx, fy, cx, cy]` in original pixels. Otherwise PyCOLMAP estimates the lens. Defaults are 6 CPU threads and `max_image_size` 2048 for feature extraction. CUDA feature extraction and matching are selected when available in PyCOLMAP unless CPU is forced. The report distinguishes this device from the training backend.
- The largest reconstruction wins by registered image count and then sparse point count. `sfm` reports the number of reconstructions, rejected filenames, coverage and mean reprojection error. `min_registered_fraction` defaults to 0.5 of the sampled frames. A rejected reconstruction remains available for diagnosis.
- Optional `validation_stride` sets aside every Nth registered image in filename order after camera calibration. Those views contribute to structure from motion. OpenSplat and background estimation use only the remaining training frames. At least one validation and three training frames must remain. Without this option, raw projects have only training views. Reuse `report.project` for subsequent trials so that calibration and validation membership stay fixed.

## Training and processing

The default `full` preset uses 30,000 iterations, original resolution, SH3 and a 1,000,000 Gaussian budget. `quick` uses 2,000 iterations, half resolution, SH1 and 250,000. Override `iterations`, `downscale` (1, 2 or 4), `sh_degree` (1–3) and `max_gaussians` independently within the importer budget. `use_masks` defaults to true. Keep `center` false for calibrated checks or a sphere.

The default `device` is `auto`. Use `gpu` to require CUDA or MPS, `cuda` or `mps` to require one backend, or `cpu` to force CPU training. The viewer reads the actual backend from the trainer log and stops when a mismatch is detected. Inspect `training.backend`, elapsed seconds, reported steps, loss and final count. Loss alone does not measure rendered quality.

An optional `optimization` object accepts `method` (`merge` using GaussSimplify or `uniform`), `max_splats`, a lower or equal `sh_degree` and `quantized` (default true for the optimization step). The result is `optimized.ply`. Background addition follows optimization and increases the final count. `export_hgs: true` also writes a float32 `preview.hgs` of the final model. The report's `model` is the final capture used for quality checks. Keep `trained.ply` for future trials.

## Compare a spherical background

Omit `background` to leave the model unchanged. To test multiple radii, start each evaluation from the same model without a sphere. Use the same quality settings as the baseline.

```json
{
  "mode": "evaluate",
  "project": "output-saari-gsplat_OK",
  "model": "saari-full/trained.ply",
  "output_dir": "saari-sphere-1500",
  "background": {"radius": 1500, "count": 16384, "views": 96, "opacity": 0.95},
  "quality": {"split": "validation", "views": 30, "width": 512,
              "min_psnr_db": 25, "min_ssim": 0.85, "max_blank_views": 0}
}
```

- The required radius is in project units. The optional `center` is a world-space XYZ triple, defaulting to the sparse point centroid. Start above `dataset.minimum_background_radius` for that center. The preflight checks training cameras, validation cameras used by the job and up to 100,000 sparse seeds. Check the trained bounds too. A larger radius reduces parallax but extreme sizes can affect clipping and precision.
- The layer contains flat, tangent SH0 Gaussians distributed over a sphere. The default count is 16,384. Up to 96 training images contribute by default. A mask projected from the seeds suppresses foreground, and each color channel uses a median across visible samples. Unseen directions use colors from nearby observed sectors. Check `background.coverage`, `measured` and `extrapolated`. Thin foreground, reflections or a moving sky can bias this estimate.
- `background.ply` contains the layer alone and `composite.ply` includes the source model. The sphere stays fixed in world coordinates and approximates infinity from inside it. Existing opaque backgrounds may hide it. Inspect the result from a calibrated camera inside the sphere. Auto-framing the entire capture places the camera outside the shell.

## Quality and decisions

Request `quality` to render the final capture at calibrated poses. `split: "auto"` prefers a COLMAP `validation/` subproject with its own image folder, cameras and poses, otherwise it reports `training`. Use `validation` explicitly to require held-out images. For externally supplied projects, keep the reference and training images disjoint. Scores on training frames measure fit only.

The viewer selects up to `views` evenly spaced records (default 30, maximum 128). All reference views must share an aspect ratio. Width defaults to the first reference width and height is derived from it. Comparisons use the full 8-bit RGB image, including the background. Keep the same split, view count, resolution and renderer when comparing trials.

| Report field | Meaning |
| --- | --- |
| `quality.mean_psnr_db` | Mean per-view PSNR in dB using RGB mean squared error and peak 255. Identical images score 120 dB. |
| `quality.mean_ssim` | Mean per-view SSIM, averaged over RGB channels and non-overlapping 8×8 windows including partial edge blocks. Population moments, constants 6.5025 and 58.5225. |
| `quality.frames[i]` | Reference, render, comparison PNG, PSNR, SSIM, mean absolute error in 8-bit units and blank-frame flag. |
| `quality.worst_view` | Zero-based index of the lowest PSNR. Inspect that comparison first. The three panels show reference, render and absolute error amplified 4×. |
| `quality.passed` | Mean PSNR and SSIM meet their minima, and the number of blank frames is at most `max_blank_views`. By default only blank views cause rejection. |

Use `min_psnr_db` and `min_ssim` from an accepted baseline for the same scene. Review fine detail and the worst frames before selecting a candidate. The thresholds in the Saari example are illustrative. Replay `render.json` with `--render` after choosing a new output directory. Set `input` to the layer alone to inspect its colors from exactly the same cameras.

## Supervision and exit codes

The process writes one JSON result to stdout. Stream stderr for progress and diagnostic messages. For machine parsing, tail `events.jsonl` in the output directory. It records phases, elapsed seconds, backend, image progress, iterations and loss when available. `manifest.json` contains the final result after the job exits, including failures once the output directory exists. A parse failure may only have stdout. The directory can also contain `sfm.log`, the last 64 KiB of trainer output in `trainer.log`, `renders/manifest.json` and comparison PNGs.

To cancel, create a file named `cancel` in the current output directory or send SIGINT where available. Optional `timeout_seconds` applies to the whole job, with zero disabling it. Cancellation is cooperative. Wait for the process to exit before inspecting final artifacts.

| Code | Decision |
| --- | --- |
| 0 | Completed. Read `model`, `project` or the inspection report. |
| 1 | Runtime or input data error. Inspect `stage`, `error` and logs. |
| 2 | Invalid job or parameters. Correct the request. |
| 3 | Reconstruction coverage, requested device or quality threshold failed. Inspect available artifacts before retrying. |
| 4 | Canceled or timed out. Use a fresh directory for a new job. |
