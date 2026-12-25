"""Exercise the training protocol without needing a network, PyCOLMAP or real photos."""

import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from bundled_training import scene


exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ)
env.pop("VIEWER_OPENSPLAT", None)


def invoke(*args, expected=0, stdin=None):
    process = subprocess.run([exe, *args], input=stdin, env=env, capture_output=True, timeout=90)
    assert process.returncode == expected, (args, process.returncode, process.stderr[-800:], process.stdout[-800:])
    result = json.loads(process.stdout)
    if "ok" in result:
        assert result["ok"] == (expected == 0) and result["exit_code"] == expected
        if result.get("manifest"):
            assert result == json.loads(Path(result["manifest"]).read_text(encoding="utf-8"))
            events = [json.loads(e) for e in Path(result["events"]).read_bytes().splitlines()]
            assert events[-1]["exit_code"] == expected
    return result


def job(spec, expected=0):
    return invoke("--train", "-", expected=expected, stdin=json.dumps(spec).encode())


def check_layer(bg):
    header, data = Path(bg["layer"]).read_bytes().split(b"end_header\n", 1)
    assert b"element vertex 256\n" in header and len(data) == 256 * 68
    assert bg["count"] == bg["measured"] + bg["extrapolated"] and 0 < bg["coverage"] < 1
    for row in struct.iter_unpack("<17f", data):
        assert all(map(math.isfinite, row))
        x, y, z = bg["center"]
        p = [a - b for a, b in zip(row, (x, -y, -z))]
        assert abs(math.sqrt(sum(x * x for x in p)) - bg["radius"]) < 1e-4
        assert row[10] == row[11] and row[12] < row[10]
        # Check that the narrow Gaussian axis is normal to the sphere.
        w, x, y, z = row[13:]
        axis = (2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x*x + y*y))
        assert abs(sum(a * b for a, b in zip(p, axis)) / bg["radius"] - 1) < 1e-5


def run(root):
    project = root / "création"
    scene(project)
    scene(project / "validation")
    (project / "validation" / "points3D.bin").unlink()
    schema = invoke("--train-schema")
    sample = invoke("--train-example")
    assert schema["properties"]["version"]["const"] == sample["version"] == 1
    assert "validation_stride" in schema["properties"]["sfm"]["properties"]
    inspect = {"mode": "inspect", "project": project.name}
    path = root / "inspect.json"
    path.write_text(json.dumps(inspect, ensure_ascii=False), encoding="utf-8")
    info = invoke("--train", str(path))
    assert info["ply_coordinate_system"] == "RDF"
    assert info["dataset"]["images"] == 2 and info["dataset"]["validation_available"]
    base = {"project": str(project), "output_dir": str(root / "result")}
    invoke("--train-json", "{", expected=2)
    invoke("--train-json", json.dumps(dict(inspect, plugin="unsafe")), expected=2)
    for invalid in [dict(images="also-images"), dict(version=2), dict(training={"downscale": 3}),
                    dict(quality={"views": 129}), dict(background={}), dict(output_dir=str(project / "out")),
                    dict(training={"center": True}, quality={}), dict(mode="evaluate")]:
        job(dict(base, **invalid), 2)
    assert not (project / "out").exists() and not (root / "result").exists()
    job(dict(base, output_dir=str(project.parent)), 1)
    job(dict(base, background={"radius": 0.1}, output_dir=str(root / "small")), 1)
    if "--bundled" not in sys.argv:
        return
    assert info["trainer"]["available"] and info["trainer"]["bundled"]
    trained = job(dict(base, training={"device": "cpu", "iterations": 2, "sh_degree": 1}))
    assert trained["training"]["backend"] == "CPU" and trained["capture"]["splats"] == 256
    assert Path(trained["trained_ply"]).is_file()
    assert trained["ply_coordinate_system"] == "RDF"
    evaluation = dict(base, mode="evaluate", model=trained["model"], output_dir=str(root / "sphere"),
                      background={"radius": 30, "center": [0, 0, 1], "count": 256}, export_hgs=True,
                      optimization={"method": "uniform", "max_splats": 128, "sh_degree": 0})
    result = job(evaluation)
    assert result["capture"]["splats"] == 384 and result["capture"]["sh_degree"] == 0
    assert Path(result["hgs"]).is_file() and Path(result["optimized_ply"]).is_file()
    assert result["ply_coordinate_system"] == "RDF"
    check_layer(result["background"])
    job(evaluation, 1)
    if "--gpu" in sys.argv:
        qa = job(dict(base, mode="evaluate", model=result["model"], output_dir=str(root / "rejected"),
                      quality={"min_psnr_db": 120, "width": 64, "views": 2}), 3)["quality"]
        assert not qa["passed"] and qa["split"] == "validation" and qa["views"] == 2
        assert 0 < qa["mean_psnr_db"] < 120 and -1 <= qa["mean_ssim"] <= 1
        assert Path(qa["frames"][0]["comparison"]).is_file()
        assert json.loads(Path(qa["render_job"]).read_bytes())["shots"][0]["camera"]["flip_x"]


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp).resolve())
