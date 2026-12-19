#pragma once

#include "document.h"
#include "display.h"

namespace viewer {

enum class Action { none, open, sample, close, frame, reset, optimize, export_hgs, export_ply, quit };

struct Interface {
    void set_scale(float scale);
    Action draw(Document &doc, hg::SceneGaussianSplatRenderContext &context);

    hg::iRect viewport;
    Display display = Display::color;
    float background = 0.13f;
    float dpi = 1.f;
    bool inspector = true;
    bool inertia = true;
    bool export_ply = false;
};

} // namespace viewer
