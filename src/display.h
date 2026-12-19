#pragma once

#include <engine/scene_gaussian_splat.h>

namespace viewer {

enum class Display { color, base, depth, sh, size, points };
const char *display_name(Display mode);
void set_display(hg::SceneGaussianSplatRenderContext &context, Display mode);

} // namespace viewer
