#include "ui.h"

#include <engine/dear_imgui.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace viewer {
namespace {

const ImVec4 accent = ImColor(25, 163, 244);
const char *const orbit_labels[] = {"Trackball", "Turntable (Y up)", "Turntable (Z up)"};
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

std::string file_size(size_t bytes) {
    char value[48];
    std::snprintf(value, sizeof(value), "%.2f MiB", bytes / 1048576.);
    return value;
}

void hint(const char *text) {
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

std::string fly_keys() {
    std::string keys;
    for (auto key : {hg::K_W, hg::K_A, hg::K_S, hg::K_D}) {
        const char *name = hg::GetKeyName(key);
        if (!name || !*name) return "WASD / ZQSD";
        keys += name;
    }
    return hg::toupper(keys);
}

bool button(const char *label, bool primary, float width = 0) {
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 107, 171, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(0, 132, 204, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(0, 93, 150, 255));
    }
    const bool clicked = ImGui::Button(label, {width, 0});
    if (primary) ImGui::PopStyleColor(3);
    return clicked;
}

void setting(const char *label, float dpi) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(muted, "%s", label);
    ImGui::SameLine(116 * dpi);
    ImGui::SetNextItemWidth(-1);
}

void optimization(Document &doc, float dpi, Action &action) {
    const auto &original = *doc.original;
    auto &recipe = doc.recipe;
    section("Optimize");
    ImGui::BeginDisabled(doc.busy());
    setting("Keep", dpi);
    float percent = float(100. * recipe.target(original.count) / original.count);
    if (ImGui::SliderFloat("##Keep", &percent, 0.f, 100.f, percent < .1f ? "%.4f%%" : "%.1f%%",
            ImGuiSliderFlags_AlwaysClamp))
        recipe.set_percent(percent, original.count);
    hint("Drag to set the budget as a percentage of the original.");
    setting("Max splats", dpi);
    if (ImGui::InputInt("##Max splats", &recipe.max_splats, 0, 0))
        recipe.max_splats = std::max(0, std::min(int(original.count), recipe.max_splats));
    hint("Type an exact count. Zero keeps all available splats.");
    field("0 = all", format_count(recipe.target(original.count)) + " splats");

    setting("Method", dpi);
    int method = recipe.uniform ? 1 : 0;
    if (ImGui::Combo("##Method", &method, "GaussSimplify\0Uniform\0"))
        recipe.uniform = method == 1;
    hint(recipe.uniform ? "Fast, evenly spaced samples in file order. Fine details can disappear."
                        : "Merge nearby Gaussians using appearance and opacity coverage.");
    setting("SH degree", dpi);
    const char *degrees[] = {"0  -  Base color", "1", "2", "3"};
    ImGui::BeginDisabled(original.degree == 0);
    ImGui::Combo("##SH degree", &recipe.degree, degrees, int(original.degree) + 1);
    ImGui::EndDisabled();
    hint("A lower spherical harmonics degree keeps less view-dependent color.");
    setting("HGS storage", dpi);
    int storage = recipe.quantized ? 0 : 1;
    if (ImGui::Combo("##Storage", &storage, "Quantized\0Float32\0"))
        recipe.quantized = storage == 0;
    hint("Quantized storage reduces disk size and may affect precision. The preview includes this change.");
    ImGui::Spacing();
    if (button("Optimize", true, ImGui::GetContentRegionAvail().x - 76 * dpi)) action = Action::optimize;
    ImGui::SameLine();
    if (button("Reset", false, -1)) doc.reset_recipe();
    hint("Restore all splats, original SH degree and quantized storage.");
    ImGui::EndDisabled();

    if (doc.optimized) {
        const auto &result = *doc.optimized;
        section("Result");
        const auto &settings = doc.applied;
        const char *method_name = settings.target(original.count) == original.count ? "All splats" :
            settings.uniform ? "Uniform" : "GaussSimplify";
        const double removed = 100. * (original.count - result.count) / original.count;
        ImGui::TextColored(accent, "%s splats", format_count(result.count).c_str());
        char change[48];
        std::snprintf(change, sizeof(change), "%.1f%% removed", removed);
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(change).x);
        ImGui::TextUnformatted(change);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, accent);
        ImGui::ProgressBar(float(result.count) / original.count, {-1, 4 * dpi}, "");
        ImGui::PopStyleColor();
        field(method_name, "SH " + std::to_string(result.degree) + (settings.quantized ? "  /  Quantized" : "  /  Float32"));
        std::snprintf(change, sizeof(change), "  (%+.1f%%)", 100. * (double(result.file_bytes) / doc.source_bytes - 1.));
        field("HGS2 size", file_size(result.file_bytes) + change);
        hint("Verified HGS2 size compared with the source file on disk. A PLY export has a different size.");
    }
}

void inspect(Document &doc, hg::SceneGaussianSplatRenderContext &ctx, float &background, float dpi,
        Action &action, bool &export_requested, Display &display) {
    auto &capture = *doc.original;
    const auto format = hg::toupper(hg::GetFileExtension(doc.path));
    ImGui::TextColored(accent, "%s", format == "HGS" ? "HGS2" : format.c_str());
    ImGui::SameLine();
    ImGui::TextWrapped("%s", hg::CutFilePath(doc.path).c_str());
    hint(doc.path.c_str());
    field("Original", format_count(capture.count) + " splats  /  SH " + std::to_string(capture.degree));
    if (capture.count != capture.source_count)
        field("Before import", format_count(capture.source_count));
    field("Source size", file_size(doc.source_bytes));
    optimization(doc, dpi, action);
    ImGui::BeginDisabled(doc.busy());
    if (button(doc.show_result ? "Export Optimized As..." : "Export Original As...", false, -1))
        export_requested = true;
    ImGui::EndDisabled();
    ImGui::Spacing();
    if (!ImGui::CollapsingHeader("Display", ImGuiTreeNodeFlags_DefaultOpen)) return;
    char value[64];
    int mode = int(display);
    ImGui::SetNextItemWidth(-1);
    const char *labels[] = {"Gaussian splats", "Base color (SH0)", "Depth", "SH energy", "Projected size", "Points (debug)"};
    if (ImGui::Combo("##Display", &mode, labels, 6)) {
        display = Display(mode);
        set_display(ctx, display);
    }
    const bool points = display == Display::points;
    if (display == Display::depth || display == Display::sh || display == Display::size) {
        const auto start = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x, height = 6 * dpi;
        const ImU32 colors[] = {IM_COL32(64, 15, 122, 255), IM_COL32(5, 173, 161, 255), IM_COL32(255, 230, 46, 255)};
        for (int i = 0; i < 2; ++i)
            ImGui::GetWindowDrawList()->AddRectFilledMultiColor({start.x + i * width / 2, start.y},
                {start.x + (i + 1) * width / 2, start.y + height}, colors[i], colors[i+1], colors[i+1], colors[i]);
        ImGui::Dummy({width, height});
        if (display == Display::depth) field("Far", "Near");
        if (display == Display::size) field("Small   /   4 px midpoint", "Large");
        if (display == Display::sh) {
            field("No directional color", "High SH energy");
            if (doc.selected()->degree == 0) ImGui::TextDisabled("SH0 has no directional coefficients.");
        }
    }
    if (!points) {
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
    field(points ? "Preview points" : "Submitted splats", format_count(ctx.result.count));
    if (!points) {
        std::snprintf(value, sizeof(value), "%.1f MiB", ctx.result.gpu_bytes / 1048576.);
        field("GPU buffers", value);
    }
    if (!ImGui::CollapsingHeader("Camera controls")) return;
    field("Toggle Fly", "V");
    field("Toggle inertia", "I");
    if (capture.camera.motion.flying()) {
        field("Move", fly_keys() + " or arrows");
        field("Look", "Left / right drag");
        field("Up / down", "Space / X");
        field("Speed", "Scroll");
        field("Fly faster", "Hold Shift");
    } else {
        field("Orbit", "Left drag");
        field("Pan", "Middle / right drag");
        field("Zoom", "Scroll");
    }
    field("Release pointer", "Esc");
    field("Frame all", "F");
    field("Reset view", "R / Double-click");
}

} // namespace

void draw_trackball_guide(const hg::iRect &viewport, const Gesture &pointer, float dpi) {
    const float alpha = pointer.ring_opacity(dpi);
    if (alpha <= 0.f) return;
    const ImVec2 center{viewport.sx + pointer.width * .5f, viewport.sy + pointer.height * .5f};
    const float radius = pointer.trackball_radius();
    auto *draw = ImGui::GetBackgroundDrawList();
    draw->PushClipRect({float(viewport.sx), float(viewport.sy)}, {float(viewport.ex), float(viewport.ey)}, true);
    // A dark edge keeps the guide legible against bright captures.
    draw->AddCircle(center, radius, IM_COL32(0, 0, 0, int(125 * alpha)), 0, 3.5f * dpi);
    draw->AddCircle(center, radius, ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, alpha)), 0, 1.5f * dpi);
    draw->PopClipRect();
}

void TrainingDialog::update() {
    using namespace std::chrono;
    if (check.valid()) {
        if (refresh) *cancel = true;
        if (check.wait_for(milliseconds(0)) != std::future_status::ready) return;
        auto result = check.get();
        if (!*cancel) {
            tool = std::move(result.first);
            project = std::move(result.second);
        } else reprobe = true;
    }
    if (!refresh) return;
    cancel = std::make_shared<std::atomic<bool>>(false);
    auto stop = cancel;
    auto r = request;
    auto known = tool;
    const bool probe = reprobe;
    refresh = reprobe = false;
    check = std::async(std::launch::async, [r, stop, known, probe] {
        auto executable = probe ? probe_trainer(r, *stop) : known;
        ProjectInfo info;
        if (!r.project.empty() && !*stop) info = inspect_project(r, *stop);
        return std::make_pair(std::move(executable), std::move(info));
    });
}

void TrainingDialog::draw(Document &doc, Action &action, float dpi, bool open) {
    auto &r = request;
    const auto size = ImGui::GetIO().DisplaySize;
    const auto alert = ImVec4(1.f, .75f, .4f, 1.f);
    const char *title = "Create Gaussian Splat";
    if (open && !doc.busy() && doc.recovery_file().empty()) {
        refresh = reprobe = true;
        ImGui::OpenPopup(title);
    }
    ImGui::SetNextWindowSize({std::min(size.x, 620 * dpi), std::min(size.y, 586 * dpi)});
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        update();
        ImGui::BeginChild("Settings", {0, -ImGui::GetFrameHeightWithSpacing() - 6 * dpi});
        auto path = [&](const char *name, const std::string &value, Action pick) {
            if (ImGui::Button(name, {178 * dpi, 0})) action = pick;
            ImGui::SameLine();
            ImGui::TextWrapped("%s", value.empty() ? "Select a path" : value.c_str());
        };
        path("Project folder...", r.project, Action::project_folder);
        path("Save PLY as...", r.destination, Action::training_output);
        if (project.layouts.size() > 1) {
            ImGui::TextColored(alert, "Multiple reconstructions detected. Choose the one to stage.");
            if (ImGui::BeginCombo("Layout", layout_name(project.selected))) {
                for (auto type : project.layouts) {
                    if (ImGui::Selectable(layout_name(type), type == project.selected)) {
                        r.layout = type;
                        refresh = true;
                    }
                }
                ImGui::EndCombo();
            }
        }
        if (project.selected != Layout::automatic)
            ImGui::TextColored(accent, "%s    /    %llu images    /    %llu points", layout_name(project.selected),
                (unsigned long long)project.images, (unsigned long long)project.points);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::PushItemWidth(178 * dpi);
        if (ImGui::InputInt("Iterations", &r.iterations, 100, 1000)) refresh = true;
        ImGui::SameLine();
        if (ImGui::Button("Quick check")) {
            r.iterations = 2000;
            r.downscale = 2;
            r.degree = 1;
            r.budget = 250000;
            refresh = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Defaults")) {
            r.iterations = 30000;
            r.downscale = 1;
            r.degree = 3;
            r.budget = 1000000;
            r.cpu = r.center = false;
            r.masks = refresh = true;
        }
        int scale = r.downscale == 4 ? 2 : r.downscale - 1;
        if (ImGui::Combo("Image downscale", &scale, "1   Original\0" "2   Half\0" "4   Quarter\0")) r.downscale = 1 << scale;
        int sh = r.degree - 1;
        if (ImGui::Combo("Maximum SH degree", &sh, "1\0" "2\0" "3\0")) {
            r.degree = sh + 1;
            refresh = true;
        }
        if (ImGui::InputInt("Gaussian budget", &r.budget, 10000, 100000)) refresh = true;
        ImGui::SameLine();
        ImGui::TextDisabled("Max %s", format_count(import_limit(r.degree)).c_str());
        int device = int(r.cpu);
        if (ImGui::Combo("Device", &device, "Auto (prefer GPU)\0CPU\0")) r.cpu = device == 1;
        ImGui::PopItemWidth();
        ImGui::Checkbox("Center and rescale", &r.center);
        hint("Leave off to preserve the project's coordinates and scale.");
        ImGui::SameLine();
        if (ImGui::Checkbox("Use image masks", &r.masks)) refresh = true;
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextWrapped("Training can occupy the GPU for a long time. The image cache and actual splat count can grow.");
        if (project.output_bytes)
            ImGui::TextDisabled("Working copy %s   /   PLY %s   /   Preview %s", file_size(project.input_bytes).c_str(),
                file_size(project.output_bytes).c_str(), file_size(project.preview_bytes).c_str());
        std::string issue;
        if (check.valid() || refresh) issue = "Checking trainer and project...";
        else {
            try { check_options(tool, r); }
            catch (const std::exception &e) { issue = e.what(); }
            if (issue.empty()) issue = r.project.empty() ? "Choose a prepared reconstruction with calibrated images and points." : project.error;
        }
        ImGui::PushTextWrapPos(0.f);
        if (!project.warning.empty()) ImGui::TextColored(alert, "%s", project.warning.c_str());
        if (!issue.empty()) ImGui::TextColored(alert, "%s", issue.c_str());
        ImGui::PopTextWrapPos();
        if (!tool.version.empty()) {
            ImGui::TextDisabled("OpenSplat %s%s", tool.version.c_str(), tool.bundled ? "  (included)" : "");
        }
        if (!tool.error.empty() || ImGui::CollapsingHeader("Training engine")) {
            path("Locate OpenSplat...", tool.path, Action::locate_trainer);
            if (!r.executable.empty() && ImGui::Button("Use default engine")) {
                r.executable.clear();
                refresh = reprobe = true;
            }
        }
        ImGui::EndChild();
        ImGui::BeginDisabled(!issue.empty() || r.destination.empty() || doc.busy());
        if (button("Start Training", true, 178 * dpi)) {
            auto job = r;
            job.executable = tool.path;
            job.layout = project.selected;
            doc.train(job);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            if (cancel) *cancel = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Recheck")) refresh = reprobe = true;
        ImGui::EndPopup();
    }

    if (doc.training()) {
        const auto status = doc.training_status();
        const float width = std::min(size.x, dpi * 540), height = 99 * dpi;
        panel("##Training", (size.x - width) / 2, std::max(0.f, size.y - height - 46 * dpi), width, height);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(accent, "%s   /   %.1f s   %s", doc.stage(), doc.elapsed(), status.backend.c_str());
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), width - 173 * dpi));
        if (ImGui::Button("Details")) details = true;
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) doc.cancel();
        if (std::string(doc.stage()) == "Training" && status.step > 0) {
            ImGui::Text("Iteration %d / %d    Loss %.6g", status.step, status.iterations, status.loss);
            ImGui::ProgressBar(float(status.step) / status.iterations, {-1, 7 * dpi}, "");
        } else if (std::string(doc.stage()) == "Preprocessing images" && status.image_total) {
            ImGui::Text("%d / %d images", status.images, status.image_total);
            ImGui::ProgressBar(float(status.images) / status.image_total, {-1, 7 * dpi}, "");
        } else if (status.step) ImGui::TextDisabled("Last iteration %d    Loss %.6g", status.step, status.loss);
        else ImGui::TextDisabled("Waiting for progress%s", std::string(1 + int(doc.elapsed() * 2) % 3, '.').c_str());
        ImGui::End();
    }
    if (details) {
        const auto status = doc.training_status();
        ImGui::SetNextWindowSize({std::min(size.x, 600 * dpi), std::min(size.y, 330 * dpi)}, ImGuiCond_Appearing);
        if (ImGui::Begin("OpenSplat details", &details, ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextWrapped("%s   %s", status.executable.c_str(), status.version.c_str());
            ImGui::TextWrapped("%s", status.command.c_str());
            if (status.exit_code >= 0) ImGui::Text("Exit code %lld", (long long)status.exit_code);
            ImGui::BeginChild("Diagnostics", {0, 0}, true, ImGuiWindowFlags_HorizontalScrollbar);
            const bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
            ImGui::TextUnformatted(status.log.c_str());
            if (follow) ImGui::SetScrollHereY();
            ImGui::EndChild();
        }
        ImGui::End();
    }
    if (!doc.training_summary.empty() && !ImGui::IsPopupOpen("Training complete")) ImGui::OpenPopup("Training complete");
    if (ImGui::BeginPopupModal("Training complete", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(475 * dpi);
        ImGui::TextUnformatted(doc.training_summary.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("OK") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            doc.training_summary.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Details")) {
            doc.training_summary.clear();
            details = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!doc.recovery_file().empty() && !doc.busy() && !ImGui::IsPopupOpen("Recover PLY")) ImGui::OpenPopup("Recover PLY");
    if (ImGui::BeginPopupModal("Recover PLY", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(480 * dpi);
        ImGui::TextUnformatted(doc.error.c_str());
        if (doc.unverified) ImGui::TextColored(alert, "Unverified file. Only the header and payload size were checked.");
        ImGui::TextWrapped("The PLY will remain here if you quit\n%s", doc.recovery_file().c_str());
        ImGui::PopTextWrapPos();
        if (button(doc.unverified ? "Save Unverified PLY As..." : "Save As...", true)) {
            action = Action::recover_output;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard PLY")) {
            doc.discard_recovered();
            doc.error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void Interface::set_scale(float scale) {
    dpi = scale;
    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    style.WindowPadding = {12, 9};
    style.FramePadding = {9, 5};
    style.ItemSpacing = {8, 6};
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

Action Interface::draw(Document &doc, hg::SceneGaussianSplatRenderContext &context) {
    auto *capture = doc.original.get();
    const bool fly = capture && capture->camera.motion.flying();
    auto orbit = capture ? capture->camera.motion.orbit_mode() : OrbitMode::trackball;
    auto &error = doc.error;
    bool export_requested = false;
    Action action = Action::none;
    const auto size = ImGui::GetIO().DisplaySize;
    const auto &style = ImGui::GetStyle();
    const float menu = ImGui::GetFrameHeight();
    const float tools = menu + 2 * style.WindowPadding.y;
    const float status = ImGui::GetTextLineHeight() + 2 * style.WindowPadding.y;
    const float side = inspector && capture && size.x >= 650 * dpi && size.y >= 180 * dpi ? std::round(324 * dpi) : 0;
    viewport = {0, int(menu + tools), int(size.x - side), int(std::max(menu + tools, size.y - status))};
    bool about = false;
    bool train = false;

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
#ifdef __APPLE__
            const char *shortcut = "Cmd+O";
#else
            const char *shortcut = "Ctrl+O";
#endif
            ImGui::BeginDisabled(doc.busy());
            if (ImGui::MenuItem("Open...", shortcut)) action = Action::open;
            if (ImGui::MenuItem("Open Houseplant Sample")) action = Action::sample;
            if (ImGui::MenuItem("Create Gaussian Splat...", nullptr, false, doc.recovery_file().empty())) train = true;
            if (ImGui::MenuItem("Export As...", nullptr, false, capture != nullptr)) export_requested = true;
            if (ImGui::MenuItem("Close", nullptr, false, capture != nullptr)) action = Action::close;
            ImGui::EndDisabled();
            ImGui::Separator();
            if (ImGui::MenuItem("Quit")) action = Action::quit;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            if (ImGui::MenuItem("Frame All", "F", false, capture != nullptr)) action = Action::frame;
            if (ImGui::MenuItem("Reset View", "R", false, capture != nullptr)) action = Action::reset;
            if (ImGui::MenuItem("First training camera", nullptr, false, doc.has_training_view)) doc.training_view();
            if (ImGui::BeginMenu("Orbit mode", capture && !fly)) {
                for (int i = 0; i < 3; ++i) {
                    if (ImGui::MenuItem(orbit_labels[i], nullptr, int(orbit) == i))
                        orbit = OrbitMode(i);
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Fly", "V", fly, capture != nullptr)) action = Action::toggle_fly;
            ImGui::MenuItem("Inertia", "I", &inertia);
            ImGui::MenuItem("Show Optimized", "C", &doc.show_result, doc.optimized != nullptr && !doc.training());
            ImGui::MenuItem("Inspector", nullptr, &inspector);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            about = ImGui::MenuItem("About Splat Workbench");
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    panel("##Toolbar", 0, menu, size.x, tools);
    ImGui::BeginDisabled(doc.busy());
    if (button("Open...", !capture, 78 * dpi)) action = Action::open;
    ImGui::EndDisabled();
    if (capture) {
        const float space = (size.x - side) / dpi;
        if (space >= 292) {
            ImGui::SameLine(108 * dpi);
            ImGui::BeginDisabled(doc.training());
            if (button("Original", !doc.show_result, 80 * dpi)) doc.show_result = false;
            ImGui::SameLine(0, 2 * dpi);
            ImGui::BeginDisabled(!doc.optimized);
            if (button("Optimized", doc.show_result, 94 * dpi)) doc.show_result = true;
            ImGui::EndDisabled();
            ImGui::EndDisabled();
            hint("Press C to compare from the same camera.");
        }
        if (space >= 493) {
            ImGui::SameLine(306 * dpi);
            if (ImGui::Button("Frame All")) action = Action::frame;
            ImGui::SameLine();
            if (ImGui::Button("Reset View")) action = Action::reset;
            hint("Press R or double-click in the 3D view.");
        }
        if (space >= 590) {
            ImGui::SameLine();
            if (button("Fly", fly, 54 * dpi)) action = Action::toggle_fly;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(
                "Toggle Fly (V)\n%s or arrows to move, drag to look.\nSpace / X to rise or descend. Scroll for speed, hold Shift to boost.",
                fly_keys().c_str());
        }
        if (space >= 670) {
            ImGui::SameLine();
            ImGui::Checkbox("Inertia", &inertia);
            hint(fly ? "Smooth movement and turns. Press I to toggle."
                     : "Smooth orbit, pan and zoom. Press I to toggle.");
            if (fly) {
                ImGui::SameLine();
                ImGui::TextColored(accent, "%.2gx", capture->camera.motion.fly_speed());
                hint("Scroll in the viewport to adjust flight speed.");
            }
        }
        if (!fly && space >= 850) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160 * dpi);
            int choice = int(orbit);
            if (ImGui::Combo("##orbit_mode", &choice, orbit_labels, 3)) orbit = OrbitMode(choice);
            hint("Trackball rotates freely. Turntable keeps the selected world axis upright.");
        }
        if (orbit != capture->camera.motion.orbit_mode())
            capture->camera.motion.set_orbit(capture->camera.orbit, orbit);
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
        inspect(doc, context, background, dpi, action, export_requested, display);
        ImGui::End();
    }
    if (!capture && !doc.busy()) {
        const float w = std::min(size.x, 310 * dpi);
        panel("##Welcome", (size.x - w) * 0.5f, size.y * 0.5f - 86 * dpi, w, 172 * dpi);
        ImGui::TextUnformatted("Drop a PLY, SPLAT, SPZ or HGS2 file");
        ImGui::Spacing();
        if (ImGui::Button("Open Gaussian Splat...", {-1, 0})) action = Action::open;
        if (ImGui::Button("Open Houseplant Sample", {-1, 0})) action = Action::sample;
        if (ImGui::Button("Create Gaussian Splat...", {-1, 0})) train = true;
        ImGui::End();
    }

    if (doc.busy() && !doc.training()) {
        const float w = std::min(float(viewport.ex), 404 * dpi);
        const float h = ImGui::GetFrameHeight() + 2 * style.WindowPadding.y;
        panel("##Progress", (viewport.ex - w) * .5f, viewport.ey - h - 14 * dpi, w, h);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(accent, "%s   %.1f s", doc.stage(), doc.elapsed());
        ImGui::SameLine(w - 89 * dpi);
        if (ImGui::Button("Cancel", {-1, 0})) doc.cancel();
        ImGui::End();
    }
    panel("##Status", 0, size.y - status, size.x, status);
    ImGui::TextColored(accent, "%s", fly ? "Fly (V)" : capture ? orbit_labels[int(orbit)] : "Forward");
    ImGui::SameLine();
    ImGui::TextDisabled("/  %s", bgfx::getRendererName(bgfx::getRendererType()));
    if (capture && size.x > 560 * dpi) {
        ImGui::SameLine(214 * dpi);
        ImGui::TextDisabled("%d x %d px", hg::GetWidth(viewport), hg::GetHeight(viewport));
    }
    if (capture && size.x > 760 * dpi) {
        ImGui::SameLine(350 * dpi);
        ImGui::PushClipRect({350 * dpi, size.y - status}, {size.x - 170 * dpi, size.y}, true);
        if (!doc.notice.empty()) ImGui::TextUnformatted(doc.notice.c_str());
        else if (fly) ImGui::TextDisabled("%s or arrows   /   Drag to look   /   Space up   /   X down", fly_keys().c_str());
        else ImGui::TextDisabled("%s   %s splats", doc.show_result ? "Optimized" : "Original",
            format_count(doc.selected()->count).c_str());
        ImGui::PopClipRect();
    }
    const float rate = ImGui::GetIO().Framerate;
    if (rate > 0 && size.x > 360 * dpi) {
        ImGui::SameLine(size.x - 156 * dpi);
        ImGui::TextDisabled("%.1f ms    %.0f fps", 1000.f / rate, rate);
    }
    ImGui::End();

    if (export_requested) ImGui::OpenPopup("Export As");
    if (ImGui::BeginPopupModal("Export As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(accent, "%s   /   %s splats   /   SH %u", doc.show_result ? "Optimized" : "Original",
            format_count(doc.selected()->count).c_str(), doc.selected()->degree);
        ImGui::Spacing();
        if (ImGui::RadioButton("HGS2", !export_ply)) export_ply = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Gaussian PLY", export_ply)) export_ply = true;
        ImGui::PushTextWrapPos(365 * dpi);
        if (export_ply)
            ImGui::TextWrapped("Float attributes and antialiasing. Custom properties and source history are omitted.");
        else
            ImGui::TextWrapped("Save the exact HGS2 preview (%s).", file_size(doc.selected()->file_bytes).c_str());
        ImGui::TextDisabled("Choose a new filename. Existing files are protected.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (button("Choose File...", true)) {
            action = export_ply ? Action::export_ply : Action::export_hgs;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (about) ImGui::OpenPopup("About");
    training.draw(doc, action, dpi, train);
    if (!error.empty() && doc.recovery_file().empty() && !ImGui::IsPopupOpen("Operation failed"))
        ImGui::OpenPopup("Operation failed");
    if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Splat Workbench");
        ImGui::TextDisabled("Powered by HARFANG 3D");
        ImGui::TextDisabled("Houseplant by Marcel Padilla (CC BY 4.0)");
        ImGui::TextDisabled("Roboto by Google (Apache 2.0)");
        ImGui::TextDisabled("GaussSimplify by neosu (@szpnygo, 3dgscloud)");
        ImGui::TextDisabled("    HARFANG fork (GPL-3.0-or-later)");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Operation failed", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(370 * dpi);
        ImGui::TextUnformatted(error.c_str());
        ImGui::PopTextWrapPos();
        if (!doc.training_status().log.empty() && ImGui::Button("OpenSplat details")) {
            training.details = true;
            error.clear();
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Button("OK", {80 * dpi, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    return action;
}

} // namespace viewer
