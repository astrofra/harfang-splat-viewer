#include "capture.h"

#include <engine/node.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <cmath>

namespace viewer {

void Camera::frame(float aspect, bool reset_orientation) {
    motion.reset();
    // Fit the bounding sphere against the smaller of the horizontal and vertical FOVs.
    const float half_angle = std::atan(std::tan(vertical_fov * 0.5f) * std::min(aspect, 1.f));
    orbit.target = center;
    orbit.distance = 1.04f * radius / std::sin(half_angle);
    orbit.min_distance = radius * 0.01f;
    orbit.max_distance = std::max(radius * 100.f, orbit.distance * 2.f);
    if (reset_orientation)
        orbit.orientation = hg::Quaternion::Identity;
}

hg::ViewState Camera::view(float aspect) const {
    return hg::ComputePerspectiveViewState(orbit.ComputeWorld(), vertical_fov,
        std::max(radius * 0.0005f, orbit.distance - 2.f * radius),
        orbit.distance + 4.f * radius, {aspect, 1.f});
}

bool open_capture(std::unique_ptr<Capture> &active, const std::string &path, float aspect, std::string &error) {
    error.clear();
    if (!hg::ends_with(path, ".hgs", hg::insensitive)) {
        error = "Choose an HGS2 file (.hgs). Convert other formats with gsplatc first.";
        return false;
    }
    auto next = std::make_unique<Capture>();
    next->path = hg::GetAbsolutePath(path);
    if (next->path.empty() || !hg::IsFile(next->path.c_str())) {
        error = "File not found: " + path;
        return false;
    }
    const auto ref = hg::LoadGaussianSplatAssetFromFile(next->path.c_str(), next->resources);
    auto &cache = next->resources.gaussian_splats;
    if (!cache.IsValidRef(ref)) {
        error = "Could not load " + next->path;
        return false;
    }
    const auto &asset = cache.Get(ref);
    if (!hg::IsValid(asset)) {
        error = hg::GetGaussianSplatAssetError(asset);
        return false;
    }

    hg::MinMax bounds;
    hg::GetGaussianSplatAssetBounds(asset, bounds, false);
    auto &camera = next->camera;
    hg::ComputeMinMaxBoundingSphere(bounds, camera.center, camera.radius);
    if (camera.radius == 0.f) {
        // A single center still has a visible Gaussian footprint.
        hg::GetGaussianSplatAssetBounds(asset, bounds, true);
        hg::ComputeMinMaxBoundingSphere(bounds, camera.center, camera.radius);
    }
    if (!std::isfinite(camera.radius) || camera.radius <= 0.f || !std::isfinite(camera.radius * 100.f)) {
        error = "The capture has invalid or unrepresentable bounds.";
        return false;
    }
    camera.frame(aspect, true);
    next->count = hg::GetGaussianSplatCount(asset);
    next->source_count = hg::GetGaussianSplatSourceCount(asset);
    next->degree = hg::GetGaussianSplatSHDegree(asset);
    hg::ScopedFile file(hg::Open(next->path.c_str(), true));
    if (file)
        next->file_bytes = hg::GetSize(file);
    auto node = next->scene.CreateNode("Capture");
    node.SetTransform(next->scene.CreateTransform());
    next->splat = next->scene.CreateGaussianSplat(ref);
    node.SetGaussianSplat(next->splat);
    active = std::move(next);
    return true;
}

std::string format_count(uint32_t count) {
    auto text = std::to_string(count);
    for (size_t i = text.size(); i > 3; i -= 3)
        text.insert(i - 3, ",");
    return text;
}

} // namespace viewer
