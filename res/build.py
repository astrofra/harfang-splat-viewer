#!/usr/bin/env python3
"""Compile the English guide to ExtendScript and run it in Adobe InDesign."""
import argparse
import json
import re
import shutil
import subprocess
import tempfile
from pathlib import Path


RES = Path(__file__).resolve().parent
ROOT = RES.parent
IMAGES = RES / "images"
SCRIPT = RES / "guide.jsx"
STEM = "HARFANG-Splat-Viewer"
WORK = ROOT / "build/tmp/pdfs"
RUN = """on run argv
    set jsx to POSIX file (item 1 of argv) as alias
    set scriptParams to {item 2 of argv}
    with timeout of 180 seconds
        tell application id "com.adobe.InDesign"
            return do script jsx language javascript with arguments scriptParams
        end tell
    end timeout
end run
"""


def example(title, views):
    """Use one job for both the illustrations and the copyable shell example."""
    shots = [{"name": v["mode"], "mode": v["mode"]} for v in views]
    if [s["mode"] for s in shots] != ["color", "depth", "size"]:
        raise ValueError("The illustration strip expects color, depth and size in that order.")
    job = {"input": "@houseplant", "output_dir": "$work/images", "width": 744, "height": 534,
           "camera": {"zoom": 1.17}, "clip": [0.8, 1.5], "shots": shots}
    lines = [
        f'app="dist/dev/{title}.app"',
        f'viewer="$app/Contents/MacOS/{title}"',
        'work="$(mktemp -d)"',
        '"$viewer" --render - <<JSON',
        '{',
        f'  "input": "{job["input"]}",',
        f'  "output_dir": "{job["output_dir"]}",',
        f'  "width": {job["width"]}, "height": {job["height"]},',
        f'  "camera": {json.dumps(job["camera"])}, "clip": {json.dumps(job["clip"])},',
        '  "shots": [',
        ',\n'.join('    ' + json.dumps(s) for s in shots),
        '  ]',
        '}',
        'JSON',
    ]
    return job, '\n'.join(lines)


def training_example(job):
    """Keep short groups of JSON parameters on one line in the code column."""
    lines = ["{"]
    for key, value in job.items():
        prefix = "  " + json.dumps(key) + ": "
        line = prefix + json.dumps(value)
        if len(line) > 49 and isinstance(value, dict):
            lines.append(prefix + "{")
            row = ""
            for name, item in value.items():
                pair = json.dumps(name) + ": " + json.dumps(item)
                if row and len(row + ", " + pair) > 49:
                    lines.append(row + ",")
                    row = ""
                row += (", " if row else "    ") + pair
            lines.append(row)
            line = "  }"
        if key == "mode" and "version" in job and len(lines) == 2:
            lines[-1] += " " + line.lstrip() + ","
        else:
            lines.append(line + ",")
    lines[-1] = lines[-1].rstrip(",")
    lines.append("}")
    if len(lines) > 17 or max(map(len, lines)) > 50:
        raise ValueError(f"Training example exceeds the page column: {lines}")
    return "\n".join(lines)


def comparison(viewer, work):
    """Measure reduction alone using a render of the original as a known reference."""
    model = viewer.parents[1] / "Resources/assets_compiled/samples/plant.hgs"
    project = work / "plant"
    (project / "images").mkdir(parents=True)
    (project / "cameras.txt").write_text("1 PINHOLE 744 534 462.46 462.46 372 267\n")
    (project / "images.txt").write_text("1 0 0 0 1 0 0 1.138094 1 plant.png\n\n")
    (project / "points3D.txt").write_text("1 0 0 0 128 128 128 0\n")
    reference = project / "images/plant.png"

    def evaluate(name, **options):
        job = dict(mode="evaluate", project=str(project), model=str(model), output_dir=str(work / name),
                   quality={"split": "training", "views": 1, "width": 744}, **options)
        run = subprocess.run([str(viewer), "--train", "-"], text=True, input=json.dumps(job),
                             stdout=subprocess.PIPE, check=True)
        return json.loads(run.stdout)

    # Render through the same calibrated projection, including its horizontal flip.
    shutil.copyfile(work / "images/color.png", reference)
    original = evaluate("original")
    shutil.copyfile(original["quality"]["frames"][0]["render"], reference)
    reduced = evaluate("reduced", optimization={"method": "merge", "max_splats": 5000})
    qa = reduced["quality"]
    shutil.copyfile(qa["frames"][0]["comparison"], work / "quality.png")
    scores = dict(original=original["capture"]["splats"], reduced=reduced["capture"]["splats"],
                  psnr=qa["mean_psnr_db"], ssim=qa["mean_ssim"])
    (work / "quality.json").write_text(json.dumps(scores, indent=2) + "\n", encoding="utf-8")


def refresh_images(title, job):
    viewer = ROOT / f"dist/dev/{title}.app/Contents/MacOS/{title}"
    if not viewer.is_file() or not shutil.which("magick"):
        raise SystemExit("Image refresh needs the macOS development build and ImageMagick.")
    WORK.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        work = Path(tmp)
        subprocess.run([str(viewer), "--smoke-reduce", "--screenshot", str(work / "viewer")],
                       check=True, stdout=subprocess.DEVNULL)
        # The window presents an opaque RGB framebuffer. Its TGA alpha channel is unused.
        subprocess.run(["magick", str(work / "viewer.tga"), "-alpha", "off", "-strip",
                        "PNG24:" + str(work / "viewer.png")], check=True)
        result = subprocess.run([str(viewer), "--render", "-"], text=True, stdout=subprocess.PIPE,
                                input=json.dumps(dict(job, output_dir=str(work / "images"))), check=True)
        report = json.loads(result.stdout)
        if not report["ok"] or any(shot["blank_frames"] for shot in report["outputs"]):
            raise RuntimeError("The viewer did not render all three illustrations.")
        comparison(viewer, work)
        IMAGES.mkdir(exist_ok=True)
        for path in [work / "viewer.png", work / "quality.png", work / "quality.json"] + [
                work / "images" / (s["name"] + ".png") for s in job["shots"]]:
            path.replace(IMAGES / path.name)


def compile_script(content):
    for page in content["training"]:
        if "example_file" in page:
            page["job"] = json.loads((ROOT / "examples" / page.pop("example_file")).read_text(encoding="utf-8"))
        if "job" in page:
            page["example"] = training_example(page.pop("job"))
        if page.get("figure") == "quality":
            scores = json.loads((IMAGES / "quality.json").read_text(encoding="utf-8"))
            page["result"] = page["result"].format(**scores)
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    content["version"] = re.search(r"project\(harfang_splat_viewer\s+VERSION\s+([\d.]+)", cmake)[1]
    content["stem"] = STEM
    data = json.dumps(content, ensure_ascii=True, indent=2)
    source = ('#target "indesign"\n'
              '// Generated by res/build.py. Edit guide.json and layout.jsxinc instead.\n'
              '#include "layout.jsxinc"\n'
              'buildViewerGuide(File($.fileName).parent, '
              'typeof arguments !== "undefined" && arguments.length ? arguments[0] : null, '
              + data + ');\n')
    SCRIPT.write_text(source, encoding="utf-8")
    print(SCRIPT, flush=True)


def clean_thin_descriptors(path):
    # InDesign 17 copies weight 250 from Roboto Thin into an optional PDF field
    # that only accepts multiples of 100. Leave the embedded fonts and offsets intact.
    pdf = path.read_bytes()
    weight = rb"/FontWeight 250"
    thin = rb"(/FontName/[A-Z]{6}\+Roboto(?:Condensed)?-Thin/FontStretch/(?:Normal|Condensed))"
    cleaned = re.sub(thin + weight + rb"(?=/ItalicAngle )", rb"\1" + b" " * len(weight), pdf)
    if pdf != cleaned:
        path.write_bytes(cleaned)


def export():
    if not shutil.which("osascript"):
        raise SystemExit("Use --jsx-only outside macOS and run guide.jsx in InDesign.")
    WORK.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        # Publish only after InDesign has completed both files and closed its document.
        run = subprocess.run(["osascript", "-", str(SCRIPT), tmp], input=RUN, text=True)
        if run.returncode:
            raise SystemExit("InDesign export failed. The previous guide is unchanged.")
        files = [RES / (STEM + ".indd"), ROOT / "documentation" / (STEM + ".pdf")]
        for dest in files:
            if not (Path(tmp) / dest.name).stat().st_size:
                raise RuntimeError(f"Empty InDesign output for {dest.name}")
        clean_thin_descriptors(Path(tmp) / files[1].name)
        for dest in files:
            dest.parent.mkdir(exist_ok=True)
            (Path(tmp) / dest.name).replace(dest)
            print(dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jsx-only", action="store_true", help="Generate guide.jsx without launching InDesign.")
    parser.add_argument("--refresh-images", action="store_true", help="Recapture the viewer, diagnostic views and quality comparison.")
    args = parser.parse_args()
    content = json.loads((RES / "guide.json").read_text(encoding="utf-8"))
    job, content["cli"]["example"] = example(content["title"], content["overview"]["views"])
    if args.refresh_images:
        refresh_images(content["title"], job)
    compile_script(content)
    if not args.jsx_only:
        export()


if __name__ == "__main__":
    main()
