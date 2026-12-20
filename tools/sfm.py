"""Turn an ordered, flat image sequence into a calibrated OpenSplat project.

The viewer runs this helper in a new scratch directory with a fixed request name.
All COLMAP caches, databases and intermediate sparse models stay in that directory.
"""

import json
from pathlib import Path
import sys


def split_validation(colmap, registered, stride):
    """Keep the SfM coordinate frame but remove held-out images before training."""
    project = Path("project")
    held = set(registered[stride - 1::stride])
    if not held or len(registered) - len(held) < 3:
        raise ValueError("validation_stride needs at least one held-out and three training views")
    train = colmap.Reconstruction(project / "sparse")
    validation = colmap.Reconstruction(train)
    dest = project / "validation"
    (dest / "sparse").mkdir(parents=True)
    (dest / "images").mkdir()
    for i in list(train.reg_image_ids()):
        image = train.image(i)
        if image.name in held:
            (project / "images" / image.name).rename(dest / "images" / image.name)
            train.deregister_frame(image.frame_id)
        else:
            validation.deregister_frame(image.frame_id)
    if not train.num_points3D():
        raise ValueError("No training points left after the validation split")
    train.write(project / "sparse")
    validation.write(dest / "sparse")
    return sorted(held)


def reconstruct(request):
    import pycolmap as colmap

    root = Path(request["images"]).resolve(strict=True)
    opt = request["sfm"]
    paths = sorted((p for p in root.iterdir() if p.suffix.lower() in {".jpg", ".jpeg", ".png"}
                    and p.is_file()), key=lambda p: p.name)
    if any(p.resolve().parent != root for p in paths):
        raise ValueError("An input image resolves outside the sequence")
    names = [p.name for p in paths][::opt["stride"]]
    if len(names) < 3:
        raise ValueError("Provide at least three overlapping JPEG or PNG views after subsampling")
    db = Path("features.db")
    threads = opt["threads"]
    gpu = colmap.has_cuda and not request["cpu"]
    device = colmap.Device.cuda if gpu else colmap.Device.cpu
    params = opt.get("intrinsics")
    reader = colmap.ImageReaderOptions()
    if params:
        reader.camera_model = "PINHOLE"
        reader.camera_params = ",".join(map(str, params))
    extraction = colmap.FeatureExtractionOptions()
    extraction.max_image_size = opt["max_image_size"]
    extraction.num_threads = threads
    extraction.use_gpu = gpu
    colmap.extract_features(db, root, image_names=names, reader_options=reader,
                            camera_mode=colmap.CameraMode.SINGLE if opt["shared_camera"] else colmap.CameraMode.PER_IMAGE,
                            extraction_options=extraction, device=device)
    matching = colmap.FeatureMatchingOptions()
    matching.num_threads = threads
    matching.use_gpu = gpu
    if opt["matching"] == "sequential":
        pairs = colmap.SequentialPairingOptions()
        pairs.overlap = opt["overlap"]
        colmap.match_sequential(db, matching_options=matching, pairing_options=pairs, device=device)
    else:
        colmap.match_exhaustive(db, matching_options=matching, device=device)

    mapper = colmap.IncrementalPipelineOptions()
    mapper.num_threads = threads
    mapper.random_seed = 0
    mapper.min_model_size = min(10, len(names))
    mapper.ba_refine_focal_length = not params
    Path("models").mkdir()
    models = colmap.incremental_mapping(db, root, Path("models"), options=mapper)
    if not models:
        raise RuntimeError("No reconstruction. Check overlap, texture, camera translation and scene motion.")
    model = max(models.values(), key=lambda m: (m.num_reg_images(), m.num_points3D()))
    registered = sorted(model.image(i).name for i in model.reg_image_ids())
    stats = dict(version=colmap.__version__, features_device="CUDA" if gpu else "CPU",
                 images=len(names), registered=len(registered), registered_fraction=len(registered) / len(names),
                 unregistered=sorted(set(names) - set(registered)), models=len(models),
                 points=model.num_points3D(), reprojection_error_px=model.compute_mean_reprojection_error())
    Path("sfm.json").write_text(json.dumps(stats, allow_nan=False), encoding="utf-8")
    if len(registered) < 3 or not stats["points"]:
        raise RuntimeError("Insufficient registered views or sparse points")
    Path("selected").mkdir()
    model.write("selected")
    colmap.undistort_images("project", "selected", root, image_names=registered, num_threads=threads)
    if opt.get("validation_stride"):
        stats["validation_images"] = split_validation(colmap, registered, opt["validation_stride"])
        Path("sfm.json").write_text(json.dumps(stats, allow_nan=False), encoding="utf-8")


if __name__ == "__main__":
    try:
        reconstruct(json.loads(Path("request.json").read_text(encoding="utf-8")))
    except ImportError as exc:
        sys.exit(f"{exc}. Install pycolmap==4.2.1 in the interpreter selected by VIEWER_PYTHON.")
    except Exception as exc:
        sys.exit(f"Reconstruction failed: {exc}")
