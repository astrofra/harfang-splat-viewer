#pragma once

#include "capture.h"
#include "display.h"
#include <array>
#include <atomic>
#include <vector>

namespace viewer {

struct Lens {
    hg::Vec3 up{0, 1, 0};
    std::array<float, 4> intrinsics{}; // normalized fx, fy, cx, cy
    bool flip_x = false;
};

struct Pose {
    int frame = 0;
    bool look_at = false, centered = true;
    hg::Vec3 eye{}, target{};
    float yaw = 0, pitch = 0, zoom = 1, distance = 0, fov = 60;
    Lens lens;
};

struct Shot {
    std::string name, type;
    Display mode = Display::color;
    int frames = 1;
    float near_z = 0, far_z = 0;
    std::vector<Pose> keys;
};

struct RenderJob {
    std::string input, output;
    int width = 1280, height = 720, fps = 30;
    hg::Vec3 background{.13f, .13f, .13f};
    std::vector<Shot> shots;
    float aspect() const { return float(width) / height; }
};

struct FrameCamera {
    hg::Vec3 eye, target;
    float fov, near_z, far_z;
    Lens lens;
    hg::ViewState view(float aspect) const;
};

RenderJob parse_job(const std::string &text, const std::string &base);
FrameCamera frame_camera(const Shot &shot, int frame, const Camera &model, float aspect);
int render_cli(const std::vector<std::string> &args, const std::string &assets);
void render_batch(const RenderJob &job, const std::string &assets, const std::atomic<bool> &cancel);

} // namespace viewer
