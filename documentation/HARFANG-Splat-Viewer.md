# HARFANG Splat Viewer for AI agents

Viewer 0.4.0 · Render job format 1 · Companion to the [illustrated guide](HARFANG-Splat-Viewer.pdf)

Use this guide with Codex, Claude Code or another agent that can run commands and inspect images. For **generation from images, reduction, HGS2/PLY export, spherical backgrounds and quality control**, start with [Training jobs](TRAINING.md). The rendering CLI below loads one capture, renders named views without the UI, writes a manifest and exits. It supports PNG stills, PNG sequences and offline H.264 video.

## Get a first view

Run from the viewer repository root. For a standalone macOS install, set `viewer` to the executable inside your app bundle and run from a writable directory. Use `"$viewer" --render-example` to check CLI support without a GPU. Rendering needs an active graphics session. PNGs need no FFmpeg.

The following job works as written with the bundled sample. **For a user capture, replace `@houseplant` with its absolute path** and serialize the job with a JSON library. Leave `camera` and `clip` unset for the first view so the viewer fits the capture.

```sh
viewer="$PWD/dist/dev/HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer"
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

## Read the response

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

## Choose a diagnostic

Compare modes at the **same camera and clipping range**. In the first job, depth and size match the front view.

| `mode` | What to inspect |
| --- | --- |
| `color` | Default view. Look for holes, detached splats, blurred edges and missing detail. |
| `base` | Base color only. Compare with `color` to isolate view-dependent shading. |
| `depth` | Near centers are yellow, distant centers violet. Blending prevents exact depth measurements. |
| `sh` | Strength of directional spherical harmonics. Yellow means high energy. SH0 captures such as Houseplant have none. |
| `size` | Larger projected splats tend toward yellow. Check those regions for softness in `color`. |
| `points` | Reduced point preview for checking spatial distribution. |

## Reframe or compare

For a closer look, choose a pixel in the original PNG, counting from (0, 0) at the top left. Convert coordinates back to full resolution if your preview was scaled. This example targets the pot rim in the sample's side view. The repository's [Python helper](../examples/refocus.py) writes a new job and keeps the camera eye fixed. Add `--frame N` to select a sequence or video frame.

```sh
python3 examples/refocus.py "$work/images/manifest.json" side 489 473 "$work/detail" --fov 22 > "$work/detail.json"
"$viewer" --render "$work/detail.json"
```

To replay a view or compare two files, copy only `eye`, `target` and `fov` from the chosen manifest frame into the next job's `camera`. Put `clip` at the job level. Match width, height, background and mode. Remove any shot-level camera overrides. For a centered close-up, reduce `fov` while keeping the same eye and target.

## Command and job reference

| Invocation | Path resolution |
| --- | --- |
| `--render job.json` | Relative to the job file's directory. |
| `--render -` | Read one UTF-8 JSON object from stdin. Paths use the working directory. |
| `--render-json '<json>'` | Pass the same object as one argument. Paths use the working directory. |
| `--render-example` | Print a sample job and exit without starting the GPU. |

- Required fields are `input`, `output_dir` and `shots`. Input accepts native HGS2, binary Gaussian PLY, SPLAT, supported SPZ or `@houseplant`. The output parent must exist. The output directory must be new. The response field `version` is invalid in a job.
- Give each of 1–128 shots a unique, case-insensitive `name` matching `[A-Za-z0-9_-]{1,64}`. Avoid Windows device names. Default output is a single `<name>.png`.
- Dimensions default to 1280 × 720, with 16–8192 pixels per axis. The optional `background` is an RGB triple in [0, 1].
- Orbit with `yaw`, `pitch` (−89° to 89°) and either positive `zoom` or `distance`. Alternatively, use `eye` and `target` triples with Y up. Vertical `fov` is 5–150 degrees. A shot's camera replaces the shared pose. Set `clip` to `[near, far]` with `0 < near < far` only when the range is known.

## Render motion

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

See the [full render contract](../specifications/RENDER_JOBS.md), [supported file variants](../specifications/ROADMAP.md#file-formats-in-version-10), [build guide](../specifications/GUIDE.md#build-on-macos) and [desktop controls](../specifications/GUIDE.md#controls).
