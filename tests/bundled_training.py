"""Train two steps on a tiny synthetic COLMAP scene using the installed helper."""

import math
from pathlib import Path
import re
from struct import pack, iter_unpack
import subprocess
import sys
import tempfile
import zlib


def chunk(kind, data):
    return pack(">I", len(data)) + kind + data + pack(">I", zlib.crc32(kind + data))


def scene(folder):
    images = folder / "images"
    images.mkdir(parents=True)
    (folder / "cameras.bin").write_bytes(pack("<QIiQQ4d", 1, 1, 1, 128, 128, 100, 100, 64, 64))
    header = pack(">IIBBBBB", 128, 128, 8, 2, 0, 0, 0)
    with (folder / "images.bin").open("wb") as poses:
        poses.write(pack("<Q", 2))
        for index, shift in enumerate((-5, 5), 1):
            name = f"view{index}.png"
            rows = b"".join(b"\0" + bytes(v for x in range(128) for v in (x + 64 + shift, y, 128))
                            for y in range(128))
            (images / name).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                                        + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
            poses.write(pack("<I7dI", index, 1, 0, 0, 0, -shift / 10, 0, 0, 1))
            poses.write(name.encode() + b"\0" + pack("<Q", 0))
    with (folder / "points3D.bin").open("wb") as points:
        points.write(pack("<Q", 256))
        for i in range(256):
            x, y = i % 16, i // 16
            points.write(pack("<Q3d3BdQ", i + 1, (x - 7.5) / 4, (y - 7.5) / 4, 5 + i % 3 / 10,
                              80 + x * 6, 32 + y * 5, 128, 0, 0))


def check(engine, backend):
    with tempfile.TemporaryDirectory(dir=".") as scratch:
        root = Path(scratch)
        scene(root / "project")
        args = [str(engine), "project", "-o", "result.ply", "-n", "2", "--sh-degree", "1"]
        if backend == "CPU":
            args.append("--cpu")
        result = subprocess.run(args, cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                encoding="utf-8", errors="replace", timeout=105)
        log = result.stdout
        print(log)
        result.check_returncode()
        if f"Using {backend}" not in log:
            raise RuntimeError(f"OpenSplat did not use {backend}")
        if backend == "MPS" and not re.search(r"loaded '.*OpenSplat\.app/Contents/Resources/default\.metallib'", log):
            raise RuntimeError("The MPS worker did not load the packaged Metal kernels")
        data = (root / "result.ply").read_bytes()
        header, payload = data.split(b"end_header\n", 1)
        if b"format binary_little_endian" not in header or b"element vertex 256\n" not in header:
            raise RuntimeError("Unexpected Gaussian PLY header")
        if len(payload) != 256 * 104 or not all(math.isfinite(x) for (x,) in iter_unpack("<f", payload)):
            raise RuntimeError("Invalid SH1 data")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(), sys.argv[2])
