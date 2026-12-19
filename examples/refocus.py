"""Write a new render job aimed at one pixel of a previously rendered frame."""
import argparse
import json
import math
from pathlib import Path


def unit(v):
    length = math.sqrt(sum(x * x for x in v))
    return [x / length for x in v]


def aim(frame, width, height, x, y):
    eye = frame["eye"]
    forward = unit([a - b for a, b in zip(frame["target"], eye)])
    right = unit([forward[2], 0, -forward[0]])
    up = [forward[1] * right[2], forward[2] * right[0] - forward[0] * right[2],
          -forward[1] * right[0]]
    focal = height / (2 * math.tan(math.radians(frame["fov"]) / 2))
    dx, dy = (x + 0.5 - width / 2) / focal, (height / 2 - y - 0.5) / focal
    return [eye[i] + forward[i] + dx * right[i] + dy * up[i] for i in range(3)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("shot")
    parser.add_argument("x", type=int, help="Pixel column from the left, starting at zero")
    parser.add_argument("y", type=int, help="Pixel row from the top, starting at zero")
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--frame", type=int, default=0)
    parser.add_argument("--fov", type=float, help="New vertical field of view in degrees")
    args = parser.parse_args()
    report = json.loads(args.manifest.read_text(encoding="utf-8"))
    frames = report["frames"].get(args.shot, [])
    if not 0 <= args.frame < len(frames):
        parser.error("Unknown shot or frame index.")
    w, h = report["width"], report["height"]
    if not (0 <= args.x < w and 0 <= args.y < h):
        parser.error("Pixel outside the source image.")
    frame = frames[args.frame]
    fov = max(5, frame["fov"] / 2) if args.fov is None else args.fov
    if not 5 <= fov <= 150:
        parser.error("FOV must be between 5 and 150 degrees.")
    target = aim(frame, w, h, args.x, args.y)
    print(json.dumps({
        "input": report["input"], "output_dir": str(args.output_dir.resolve()),
        "width": w, "height": h, "background": report["background"],
        "camera": {"eye": frame["eye"], "target": target, "fov": fov},
        "shots": [{"name": mode, "mode": mode} for mode in ("color", "depth", "sh", "size")],
    }))


if __name__ == "__main__":
    main()
