# HARFANG Splat Viewer

[View and optimize](specifications/GUIDE.md) 3D Gaussian splats in HGS2, PLY, SPLAT or SPZ format. Compare the original and optimized versions from the same viewpoint, then export to HGS2 or PLY. [JSON render jobs](specifications/RENDER_JOBS.md) automate PNG snapshots, image sequences and H.264 video.

![HARFANG Splat Viewer showing the optimized Houseplant model and the reduction settings](specifications/screenshots/houseplant-reduced.png)

*[Houseplant by Marcel Padilla](assets/NOTICE.txt), reduced from 113,648 to 50,000 splats.*

**File → Train with OpenSplat…** [creates a Gaussian PLY](specifications/GUIDE.md#train-a-capture) from calibrated images and sparse points. Training runs locally in a separate process. The viewer stays usable while it runs.

## Dependencies

- A C++14 compiler and CMake 3.26+, plus Ninja for the [macOS build script](rebuild.sh)
- [HARFANG 3D C++ SDK](specifications/INTEGRATION_SDK.md) with Dear ImGui, matching core shaders and the `assetc` toolchain, including `gauss_simplify`
- FFmpeg with libx264 for video export only
- [OpenSplat](specifications/OPENSPLAT.md) with its own runtime libraries for training only
