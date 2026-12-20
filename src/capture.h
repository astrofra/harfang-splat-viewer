#pragma once

#include "navigation.h"
#include <engine/scene_gaussian_splat.h>
#include <memory>
#include <string>

namespace viewer {

const float vertical_fov = hg::Pi / 3.f;

struct Camera {
    hg::TrackballController orbit;
    Navigation motion;
    hg::Vec3 center = hg::Vec3::Zero;
    float radius = 1.f;
    float fov = vertical_fov;
    bool colmap_view = false;

    void frame(float aspect, bool reset_orientation);
    hg::ViewState view(float aspect) const;
};

// Each document owns a separate resource cache, including on same-path reloads.
struct Capture {
    std::shared_ptr<struct WorkDirectory> backing;
    hg::PipelineResources resources;
    hg::Scene scene;
    hg::GaussianSplat splat;
    hg::GaussianSplatModelRef model;
    Camera camera;
    std::string path;
    uint32_t count = 0, source_count = 0, degree = 0;
    size_t file_bytes = 0;

    bool prepare(const std::string &filename, std::string &error);
    void attach(float aspect);
};

bool open_capture(std::unique_ptr<Capture> &active, const std::string &path, float aspect, std::string &error);
std::string format_count(uint32_t count);

} // namespace viewer
