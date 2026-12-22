"""Stage the Release component and publish only a successful Inno Setup build."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "build" / "package"


def compiler():
    if "ISCC" in os.environ:
        return os.environ["ISCC"]
    if path := shutil.which("ISCC.exe"):
        return path
    roots = [Path(os.environ["LOCALAPPDATA"]) / "Programs",
             Path(os.environ["ProgramFiles"]), Path(os.environ["ProgramFiles(x86)"])]
    for version in (7, 6):
        for root in roots:
            path = root / f"Inno Setup {version}" / "ISCC.exe"
            if path.is_file():
                return path
    portable = ROOT / "out" / "inno" / "ISCC.exe"
    if portable.is_file():
        return portable
    sys.exit("Install Inno Setup or set ISCC to the path of ISCC.exe.")


def package(cmake, build, config, trainer):
    if config != "Release":
        sys.exit("The Windows installer requires a Release build.")
    iscc = compiler()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT) as temp:
        stage = Path(temp) / "app"
        subprocess.run([cmake, "--install", build, "--config", config, "--component",
                        "viewer", "--prefix", stage], check=True)
        required = ["splat-workbench.exe", "assets_compiled/samples/plant.hgs", "LICENSE",
                    "tools/gauss_simplify.exe", "msvcp140.dll", "tools/vcomp140.dll",
                    "documentation/Splat-Workbench.md", "documentation/Splat-Workbench.pdf"]
        if trainer == "1":
            required.extend(["tools/opensplat/opensplat.exe", "tools/opensplat/torch_cuda.dll"])
        for name in required:
            if not (stage / name).is_file():
                sys.exit(f"Missing installer input: {name}")
        subprocess.run([iscc, f"/DStage={stage}", f"/O{temp}", Path(build) / "install.iss"], check=True)
        (setup,) = Path(temp).glob("*-Setup.exe")
        print("Created", setup.replace(OUTPUT / setup.name))


if __name__ == "__main__":
    try:
        package(*sys.argv[1:])
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
