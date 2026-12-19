#pragma once

#include "capture.h"

namespace viewer {

enum class Action { none, open, sample, close, frame, reset, quit };

struct Interface {
    void set_scale(float scale);
    Action draw(Capture *capture, hg::SceneGaussianSplatRenderContext &context);

    hg::iRect viewport;
    std::string error;
    float background = 0.13f;
    float dpi = 1.f;
    bool inspector = true;
    bool inertia = true;
};

} // namespace viewer
