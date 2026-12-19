#include "display.h"

namespace viewer {

const char *display_name(Display mode) {
    static const char *names[] = {"color", "base", "depth", "sh", "size", "points"};
    return names[int(mode)];
}

void set_display(hg::SceneGaussianSplatRenderContext &ctx, Display mode) {
    const bool diagnostic = mode == Display::depth || mode == Display::sh || mode == Display::size;
    const std::string root = diagnostic ? std::string("core/debug_") + display_name(mode) : "core/gaussian_splatting";
    if (ctx.shader_root != root) {
        hg::DestroySceneGaussianSplatRenderContext(ctx);
        ctx = hg::CreateSceneGaussianSplatRenderContextFromAssets(root.c_str());
    }
    ctx.mode = mode == Display::points ? hg::GSDM_Points : hg::GSDM_Native;
    ctx.settings.max_sh_degree = mode == Display::base ? 0 : 3;
}

} // namespace viewer
