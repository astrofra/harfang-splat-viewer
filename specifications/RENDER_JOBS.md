# Automated snapshots, sequences and video

## Purpose

A single invocation loads one capture, renders one or more named shots and exits. An agent can read the output paths and camera poses, inspect the PNGs and submit a more targeted job. A still uses the same Gaussian renderer as the desktop viewer. Rendering uses a hidden window and a GPU framebuffer at the requested pixel size. A working Metal or Direct3D 11 graphics session is required. The window, ImGui, desktop, cursor, screen density and navigation inertia never enter the images.

This is an offline renderer. The [live recorder design](LIVE_RECORDING.md) covers a separate interactive workflow.

## Command line

- `--render job.json` reads UTF-8 JSON. Relative paths resolve beside the job file.
- `--render -` reads a single JSON object from standard input. `--render-json '…'` accepts the same object as one argument. Both resolve paths against the invocation directory.
- `--render-example` prints a usable job and exits without opening a window. The [sample job](../examples/inspect.json) requires no external capture or FFmpeg.
- Standard output carries one JSON result. Diagnostics and encoder messages go to standard error. Exit 0 means the whole job was published. Exit 2 means invalid arguments or job data. Exit 1 means a loading, rendering, encoding or filesystem error. Errors include `ok: false` and an English `error` string. There are no dialogs.

```json
{
  "input": "@houseplant",
  "output_dir": "inspection",
  "width": 960,
  "height": 720,
  "shots": [
    {"name": "front"},
    {"name": "range", "mode": "depth"},
    {"name": "side", "camera": {"yaw": 80, "pitch": 12, "zoom": 1.15}}
  ]
}
```

## Job format, version 1

Use a JSON object with the following fields. Unknown keys, wrong types, non-finite numbers, duplicate shot names, invalid camera paths and incompatible sizes are errors. Validate the entire job before producing output.

| Field | Contract |
| --- | --- |
| `input` | Required local HGS2, Gaussian PLY, SPLAT or supported SPZ path. `@houseplant` selects the bundled sample. |
| `output_dir` | Required new directory under an existing parent. A job never replaces an existing deliverable. Use a fresh name for each run. |
| `width`, `height` | Pixel dimensions, default 1280 × 720, each 16–8192. Video requires even dimensions. |
| `fps` | Integer 1–120, default 30. The same cadence applies to every shot. |
| `background` | Three display RGB values in [0,1], default [0.13,0.13,0.13]. |
| `camera`, `clip` | Optional shared static pose and clipping range. Use these to align multiple diagnostic passes. Each shot can replace either value independently. |
| `shots` | Required array of 1–128 named shots. The total frame budget is 100,000. |

| Shot field | Contract |
| --- | --- |
| `name` | Required portable file stem, 1–64 ASCII letters, digits, underscores or hyphens. Names are unique ignoring case. |
| `type` | `still` (default), `sequence` or `video`. |
| `frames` | A still has one frame. Set an explicit positive count for sequences and videos. Frame indices start at zero. An N-frame video lasts N/fps seconds. |
| `mode` | `color` (default), `base`, `depth`, `sh`, `size` or `points`. |
| `camera` | Omit for automatic framing, give one pose, or use an array of poses with integer `frame` indices for a camera path. |
| `clip` | Optional fixed [near, far] in world units, with 0 < near < far. Useful for comparing depth across viewpoints. Otherwise the renderer fits the clipping planes to the capture and camera. |

### Cameras

The coordinate frame is the imported capture's world space. A pose looks at `target` (default capture bounds center) with positive Y up. Vertical `fov` is in degrees, default 60, range 5–150.

- **Orbit** uses `yaw` and `pitch` in degrees, default zero. At zero the eye is on the negative Z side, looking along positive Z. Positive yaw moves the eye towards positive X and positive pitch raises it. Keep pitch between −89° and +89°. `zoom` is a positive multiplier of the automatic framing magnification. Use `distance` instead for a positive absolute eye-to-target distance.
- **Look-at** uses an explicit `eye` triple and a target. Avoid coincident eye and target or a direction parallel to the up axis. Orbit controls are unavailable with an explicit eye.
- **Calibrated views** use a static `eye` and explicit `target`. Optional `up` sets the world-space up vector. Boolean `flip_x` mirrors the horizontal projection about the optical center. Set `intrinsics` to `[fx/width, fy/height, cx/width, cy/height]` instead of `fov` for a pinhole lens with a top-left pixel origin. [Training jobs](../documentation/HARFANG-Splat-Viewer.md#quality-and-decisions) record these settings in `render.json`. Keep them when replaying a calibrated shot.
- A path begins at frame 0, ends at `frames - 1` and uses strictly increasing indices. Use the same camera model throughout. Each pose has its own defaults. Interpolate the resolved eye or orbit angles and distance, target and FOV linearly between keys, including both endpoints. Yaw is unwrapped, so 0 to 360 makes a turn. Frame selection never depends on wall time.
- For an exact repeat, use the resolved eye, target, FOV and clip range in `manifest.json` at the same resolution.

```json
{
  "input": "@houseplant",
  "output_dir": "motion",
  "width": 1280,
  "height": 720,
  "fps": 24,
  "shots": [
    {"name": "orbit", "type": "video", "frames": 96,
     "camera": [{"frame": 0, "yaw": 0}, {"frame": 95, "yaw": 360}]},
    {"name": "layers", "type": "sequence", "mode": "depth", "frames": 3,
     "camera": [{"frame": 0, "yaw": -30}, {"frame": 2, "yaw": 30}]}
  ]
}
```

## Visual diagnostics

The interactive Display selector and batch jobs share the same modes. The diagnostic shaders replace each Gaussian's color before normal opacity filtering, sorting and compositing. These are blended visualizations. They cannot be decoded into exact per-pixel measurements.

| Mode | Interpretation |
| --- | --- |
| `color` | Full view-dependent color with all available spherical harmonics. |
| `base` | DC color only. Compare against color at the same angle to isolate directional effects. |
| `depth` | Linear camera-space depth of the Gaussian center between the active clipping planes. Near is yellow, middle is teal and far is dark violet. |
| `sh` | L2 norm of all stored non-DC RGB coefficients. Map magnitude m to m/(1+m). Violet indicates zero energy, teal moderate and yellow high. SH0 has no directional coefficients. |
| `size` | Major-axis standard deviation in screen pixels, mapped as s/(s+4). Teal means four pixels. Yellow identifies large projected footprints. |
| `points` | HARFANG's reduced point preview, using base colors. |

## Files and automation

Write `<name>.png` for a still, `<name>/000000.png` and subsequent six-digit frames for a sequence, or `<name>.mp4` for a silent H.264 video. Feed opaque RGBA frames to a separate FFmpeg process at constant frame rate, using libx264 and yuv420p. Find `ffmpeg` on `PATH` or set `VIEWER_FFMPEG` to its absolute path. Jobs cannot select an executable. PNG jobs do not require FFmpeg.

The result includes the absolute manifest path, capture statistics and a list of output paths or sequence patterns. The manifest groups frame records under `frames[shot_name]`. Each includes the resolved camera, frame index, time in seconds, submitted count, foreground pixel count and image-space bounds. PNG frames include an absolute `path`. Foreground counts pixels whose red, green or blue value differs from the requested background by more than three 8-bit levels. Bounds use top-left origin and an exclusive right and bottom edge. A null box flags a blank or very low contrast frame for inspection. Keep the final images as the reference when assessing quality.

Read back an offscreen color attachment through bgfx. Wait for the reported completion frame before reusing the buffer. Finish and check every encoder before publishing the directory in one rename. On an error, report the failing operation and remove the private staging data. Preserve the source and all previous outputs.

## Acceptance checks

- Render Houseplant twice, compare decoded pixels, check orientation and color order, verify the requested dimensions and absence of UI, and replay a camera from the manifest.
- Compare color, base, depth, SH and projected size at the same pose. Check the constant SH0 response on Houseplant and spatial variation on an SH3 capture with directional color.
- Render a short sequence and video on the same path. Verify endpoints, numbering, frame count, H.264 format, cadence and duration. Check that the MP4 decodes.
- Exercise relative and Unicode paths, stdin, invalid inputs, odd video sizes, missing FFmpeg, encoder failure and an existing destination. No failure may replace an older render or leave a partial output directory.

## Implementation and verification

The viewer remains a C++14 SDK client. [Shader staging](../cmake/DiagnosticShaders.cmake) creates variants of the installed projection kernel inside the build directory. Each variant keeps the SDK's covariance, culling and compositing behavior. The regular color kernel stays unchanged. Framebuffer readback uses the classic Forward pipeline and a single reusable RGBA8 staging texture. The offline encoder blocks until FFmpeg accepts each frame, so processing speed never changes video duration.

On macOS Metal, Houseplant rendered to a 321 × 197 framebuffer and replaying a stored camera reproduced the same PNG bytes. A four-second 1280 × 720 orbit produced 96 H.264 frames at 24 fps and decoded cleanly. In a separate SH3 capture, a 640 × 400 view revealed a small object near the bottom edge. A second job used the saved eye and a narrower FOV to isolate it in full color, depth, projected size and SH energy. The [CLI tests](../tests/render_jobs.py) cover validation, image sequences, exact replay, protected destinations and FFmpeg errors. Native Windows DX11 results remain to be verified.
