# Inspecting Gaussian splats with Codex

The [render job reference](RENDER_JOBS.md) describes the viewer's JSON interface. On macOS, the development executable is `dist/dev/HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer`. Run `./rebuild.sh` if it needs rebuilding. The viewer consumes the installed HARFANG SDK.

For a quick inspection from this repository, create a unique workspace and pipe a job to the executable.

```sh
mkdir -p out
work="$(mktemp -d "$PWD/out/inspect.XXXXXX")"
viewer="$PWD/dist/dev/HARFANG Splat Viewer.app/Contents/MacOS/HARFANG Splat Viewer"
"$viewer" --render - <<JSON
{"input":"@houseplant","output_dir":"$work/images","width":960,"height":720,
 "shots":[{"name":"front"},{"name":"side","camera":{"yaw":80,"pitch":12}},
          {"name":"depth","mode":"depth"},{"name":"energy","mode":"sh"}]}
JSON
```

Use the requested capture path for `input`. For arbitrary paths, serialize the job with a JSON library. Read the one-line response, then open the returned PNG paths with the image viewer. A successful process can still show an empty view. Check `blank_frames` and `frames[shot_name][index].bounds_px` in the manifest.

For a closer look, copy `eye`, `target` and `fov` into a new job's `camera` object and `clip` into its own field. Reduce `fov` or change `target` to reframe. Keep the camera and clipping range unchanged for before-and-after comparisons. SH0 captures have no directional energy. The depth colors show blended splat centers, so use them as a visual diagnostic. Job paths resolve from the job file or from the current directory when using stdin. Use a new output directory for each run.

## Aim at a feature in a first image

Pick a pixel from the original PNG, counting from zero at the top left. If the preview was resized, convert the coordinates back to the original dimensions. In the example above, the pixel at (489, 473) in `side.png` is near the rim of the plant pot. Use the [Python 3 helper](../examples/refocus.py) to aim a closer shot at that pixel.

```sh
python3 examples/refocus.py "$work/images/manifest.json" side 489 473 "$work/detail" --fov 22 > "$work/detail.json"
"$viewer" --render "$work/detail.json"
```

Open `$work/detail/color.png`, then compare it with `depth.png`, `sh.png` and `size.png`. For another pass, use the new manifest and a fresh destination. The helper also accepts `--frame N` for a frame from a sequence or video. Omit `--fov` to halve the vertical field of view, down to 5 degrees.

The helper needs only the Python standard library. It writes a JSON job to stdout, so you can also pipe it directly to the viewer with `--render -`. It keeps the eye fixed and transforms the selected pixel's direction into world space using the recorded camera. The target lies one unit along the original optical axis. Its distance does not measure the depth of the selected object.
