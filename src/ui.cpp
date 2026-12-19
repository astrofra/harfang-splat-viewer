#include "ui.h"

#include <engine/dear_imgui.h>
#include <foundation/path_tools.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace viewer {
namespace {

const ImVec4 accent = ImColor(25, 163, 244);
const ImVec4 muted = ImColor(158, 169, 183);
constexpr ImGuiWindowFlags fixed_panel = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

void panel(const char *id, float x, float y, float width, float height, bool scroll = false) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin(id, nullptr, fixed_panel | (scroll ? 0 : ImGuiWindowFlags_NoScrollbar));
}

void field(const char *name, const std::string &value) {
    ImGui::TextColored(muted, "%s", name);
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(value.c_str()).x);
    ImGui::TextUnformatted(value.c_str());
}

void section(const char *title) {
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextUnformatted(title);
    ImGui::Spacing();
}

void inspect(Capture &capture, hg::SceneGaussianSplatRenderContext &ctx, float &background, float dpi) {
    const auto name = hg::CutFilePath(capture.path);
    ImGui::TextColored(accent, "HGS2");
    ImGui::SameLine();
    ImGui::TextWrapped("%s", name.c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", capture.path.c_str());

    section("Capture");
    field("Splats", format_count(capture.count));
    if (capture.count != capture.source_count)
        field("Source splats", format_count(capture.source_count));
    field("SH degree", std::to_string(capture.degree));
    char value[64];
    std::snprintf(value, sizeof(value), "%.2f MiB", capture.file_bytes / 1048576.);
    field("File size", value);

    section("Display");
    int mode = ctx.mode == hg::GSDM_Native ? 0 : 1;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##Display", &mode, "Gaussian splats\0Points (debug)\0"))
        ctx.mode = mode ? hg::GSDM_Points : hg::GSDM_Native;
    if (mode == 0) {
        float opacity = capture.splat.GetOpacity();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##Opacity", &opacity, 0.f, 1.f, "Opacity   %.2f"))
            capture.splat.SetOpacity(opacity);
    } else {
        ImGui::TextWrapped("Reduced point preview using base color only.");
    }

    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(muted, "Background");
    const float swatches[] = {0.02f, 0.13f, 0.36f, 0.72f, 0.96f};
    const float size = 19 * dpi;
    for (int i = 0; i < 5; ++i) {
        const float gray = swatches[i];
        ImGui::SameLine(0, 6 * dpi);
        ImGui::PushID(i);
        if (ImGui::ColorButton("##Background", {gray, gray, gray, 1},
                ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, {size, size}))
            background = gray;
        if (background == gray) {
            const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect({a.x - dpi, a.y - dpi}, {b.x + dpi, b.y + dpi},
                ImGui::GetColorU32(accent), 2 * dpi, 0, 1.5f * dpi);
        }
        ImGui::PopID();
    }
    section("Rendering");
    field(mode ? "Preview points" : "Submitted splats", format_count(ctx.result.count));
    if (!mode) {
        std::snprintf(value, sizeof(value), "%.1f MiB", ctx.result.gpu_bytes / 1048576.);
        field("GPU buffers", value);
    }
    section("Camera");
    field("Orbit", "Left drag");
    field("Pan", "Middle / right drag");
    field("Zoom", "Scroll");
    field("Frame all", "F");
    field("Reset view", "R");
}

} // namespace

void Interface::set_scale(float scale) {
    dpi = scale;
    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    style.WindowPadding = {12, 9};
    style.FramePadding = {9, 5};
    style.ItemSpacing = {8, 7};
    style.WindowBorderSize = 0;
    style.WindowRounding = 0;
    style.FrameRounding = 2;
    style.ScrollbarSize = 10;
    style.Colors[ImGuiCol_Text] = ImColor(232, 235, 239);
    style.Colors[ImGuiCol_TextDisabled] = muted;
    style.Colors[ImGuiCol_WindowBg] = ImColor(29, 32, 36);
    style.Colors[ImGuiCol_PopupBg] = ImColor(36, 40, 45);
    style.Colors[ImGuiCol_MenuBarBg] = ImColor(25, 28, 32);
    style.Colors[ImGuiCol_FrameBg] = ImColor(43, 47, 53);
    style.Colors[ImGuiCol_Button] = ImColor(47, 52, 59);
    style.Colors[ImGuiCol_ButtonHovered] = ImColor(60, 68, 78);
    style.Colors[ImGuiCol_ButtonActive] = ImColor(69, 81, 95);
    style.Colors[ImGuiCol_Separator] = ImColor(48, 54, 61);
    style.Colors[ImGuiCol_CheckMark] = style.Colors[ImGuiCol_SliderGrab] = accent;
    style.ScaleAllSizes(scale);
    ImGui::GetStyle() = style;
}

Action Interface::draw(Capture *capture, hg::SceneGaussianSplatRenderContext &context) {
    Action action = Action::none;
    const auto size = ImGui::GetIO().DisplaySize;
    const auto &style = ImGui::GetStyle();
    const float menu = ImGui::GetFrameHeight();
    const float tools = menu + 2 * style.WindowPadding.y;
    const float status = ImGui::GetTextLineHeight() + 2 * style.WindowPadding.y;
    const float side = inspector && capture && size.x >= 650 * dpi && size.y >= 180 * dpi ? std::round(266 * dpi) : 0;
    viewport = {0, int(menu + tools), int(size.x - side), int(std::max(menu + tools, size.y - status))};
    bool about = false;

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
#ifdef __APPLE__
            const char *shortcut = "Cmd+O";
#else
            const char *shortcut = "Ctrl+O";
#endif
            if (ImGui::MenuItem("Open...", shortcut)) action = Action::open;
            if (ImGui::MenuItem("Open Houseplant Sample")) action = Action::sample;
            if (ImGui::MenuItem("Close", nullptr, false, capture != nullptr)) action = Action::close;
            ImGui::Separator();
            if (ImGui::MenuItem("Quit")) action = Action::quit;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            if (ImGui::MenuItem("Frame All", "F", false, capture != nullptr)) action = Action::frame;
            if (ImGui::MenuItem("Reset View", "R", false, capture != nullptr)) action = Action::reset;
            ImGui::MenuItem("Inertia", "I", &inertia);
            ImGui::MenuItem("Inspector", nullptr, &inspector);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            about = ImGui::MenuItem("About HARFANG Splat Viewer");
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    panel("##Toolbar", 0, menu, size.x, tools);
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 107, 171, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(0, 132, 204, 255));
    if (ImGui::Button("Open...", {82 * dpi, 0})) action = Action::open;
    ImGui::PopStyleColor(2);
    if (capture) {
        ImGui::SameLine();
        if (ImGui::Button("Frame All")) action = Action::frame;
        ImGui::SameLine();
        if (ImGui::Button("Reset View")) action = Action::reset;
        if (size.x - side >= 365 * dpi) {
            ImGui::SameLine();
            ImGui::Checkbox("Inertia", &inertia);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Smooth orbit, pan and zoom. Press I to toggle.");
        }
    }
    if (side > 0) {
        ImGui::SameLine(viewport.ex + style.WindowPadding.x);
        ImGui::TextUnformatted("Inspector");
        ImGui::GetWindowDrawList()->AddLine({float(viewport.ex), float(viewport.sy) - dpi},
            {float(viewport.ex) + 96 * dpi, float(viewport.sy) - dpi}, ImGui::GetColorU32(accent), 2 * dpi);
    }
    ImGui::End();

    if (side > 0) {
        panel("##Inspector", float(viewport.ex), float(viewport.sy), side, float(hg::GetHeight(viewport)), true);
        inspect(*capture, context, background, dpi);
        ImGui::End();
    }
    if (!capture) {
        const float w = std::min(size.x, 310 * dpi);
        panel("##Welcome", (size.x - w) * 0.5f, size.y * 0.5f - 72 * dpi, w, 144 * dpi);
        ImGui::TextUnformatted("Drop an HGS2 file here");
        ImGui::Spacing();
        if (ImGui::Button("Open Gaussian Splat...", {-1, 0})) action = Action::open;
        if (ImGui::Button("Open Houseplant Sample", {-1, 0})) action = Action::sample;
        ImGui::End();
    }

    panel("##Status", 0, size.y - status, size.x, status);
    ImGui::TextColored(accent, "Forward");
    ImGui::SameLine();
    ImGui::TextDisabled("/  %s", bgfx::getRendererName(bgfx::getRendererType()));
    if (capture && size.x > 560 * dpi) {
        ImGui::SameLine(175 * dpi);
        ImGui::TextDisabled("%d x %d px", hg::GetWidth(viewport), hg::GetHeight(viewport));
    }
    const float rate = ImGui::GetIO().Framerate;
    if (rate > 0 && size.x > 360 * dpi) {
        ImGui::SameLine(size.x - 156 * dpi);
        ImGui::TextDisabled("%.1f ms    %.0f fps", 1000.f / rate, rate);
    }
    ImGui::End();

    if (about) ImGui::OpenPopup("About");
    if (!error.empty() && !ImGui::IsPopupOpen("Unable to open capture"))
        ImGui::OpenPopup("Unable to open capture");
    if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("HARFANG Splat Viewer");
        ImGui::TextDisabled("Houseplant by Marcel Padilla (CC BY 4.0)");
        ImGui::TextDisabled("Roboto by Google (Apache 2.0)");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Unable to open capture", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(370 * dpi);
        ImGui::TextUnformatted(error.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("OK", {80 * dpi, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    return action;
}

} // namespace viewer
