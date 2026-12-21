#include "capture.h"

#include <engine/node.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <cmath>

namespace viewer {

void Camera::frame(float aspect, bool reset_orientation) {
    if (reset_orientation) {
        fov = vertical_fov;
        colmap_view = false;
        orbit.orientation = motion.orbit_mode() == OrbitMode::turntable_z
            ? hg::QuaternionFromAxisAngle(hg::Pi * .5f, hg::Vec3::Right)
            : hg::Quaternion::Identity;
        // Reset View restores the pose without changing the selected controls.
        motion.align_view(orbit);
    } else {
        motion.set_orbit(orbit, motion.orbit_mode()); // Frame All returns to orbit around the capture.
    }
    // Fit the bounding sphere against the smaller of the horizontal and vertical FOVs.
    const float half_angle = std::atan(std::tan(fov * 0.5f) * std::min(aspect, 1.f));
    orbit.target = center;
    orbit.distance = 1.04f * radius / std::sin(half_angle);
    orbit.min_distance = radius * 0.01f;
    orbit.max_distance = std::max(radius * 100.f, orbit.distance * 2.f);
}

hg::ViewState Camera::view(float aspect) const {
    const auto world = orbit.ComputeWorld();
    // After flying, the orbit pivot may be far from the capture.
    const float depth = std::max(0.f, hg::Dot(center - hg::GetT(world), hg::GetZ(world)));
    auto state = hg::ComputePerspectiveViewState(world, fov,
        std::max(radius * 0.0005f, depth - 2.f * radius), depth + 4.f * radius, {aspect, 1.f});
    // COLMAP has +Y down. Keep the view transform rigid and reverse the screen X axis
    // after the 180-degree roll used to put the image upright.
    if (colmap_view) state.proj.m[0][0] *= -1.f;
    return state;
}

bool open_capture(std::unique_ptr<Capture> &active, const std::string &path, float aspect, std::string &error) {
    auto next = std::make_unique<Capture>();
    if (!next->prepare(path, error)) return false;
    next->attach(aspect);
    active = std::move(next);
    return true;
}

bool Capture::prepare(const std::string &filename, std::string &error) {
    error.clear();
    if (!hg::ends_with(filename, ".hgs", hg::insensitive)) {
        error = "The preview must be an HGS2 file.";
        return false;
    }
    path = hg::GetAbsolutePath(filename);
    if (path.empty() || !hg::IsFile(path.c_str())) {
        error = "File not found: " + filename;
        return false;
    }
    model = hg::LoadGaussianSplatAssetFromFile(path.c_str(), resources);
    auto &cache = resources.gaussian_splats;
    if (!cache.IsValidRef(model)) {
        error = "Could not load " + path;
        return false;
    }
    const auto &asset = cache.Get(model);
    if (!hg::IsValid(asset)) {
        error = hg::GetGaussianSplatAssetError(asset);
        return false;
    }

    hg::MinMax bounds;
    hg::GetGaussianSplatAssetBounds(asset, bounds, false);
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
    count = hg::GetGaussianSplatCount(asset);
    source_count = hg::GetGaussianSplatSourceCount(asset);
    degree = hg::GetGaussianSplatSHDegree(asset);
    file_bytes = hg::GetFileInfo(path.c_str()).size;
    return true;
}

void Capture::attach(float aspect) {
    camera.frame(aspect, true);
    auto node = scene.CreateNode("Capture");
    node.SetTransform(scene.CreateTransform());
    splat = scene.CreateGaussianSplat(model);
    node.SetGaussianSplat(splat);
}

std::string format_count(uint32_t count) {
    auto text = std::to_string(count);
    for (size_t i = text.size(); i > 3; i -= 3)
        text.insert(i - 3, ",");
    return text;
}

} // namespace viewer
