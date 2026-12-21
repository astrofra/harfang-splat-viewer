#include "ui.h"
#include "opensplat.h"
#include "train_job.h"
#include "render_job.h"
#include "work_directory.h"

#include <engine/assets.h>
#include <engine/compute.h>
#include <engine/dear_imgui.h>
#include <engine/scene_forward_pipeline.h>
#include <foundation/clock.h>
#include <foundation/path_tools.h>
#include <foundation/profiler.h>
#include <foundation/string.h>
#include <platform/input_system.h>
#include <platform/platform.h>
#include <platform/window_system.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <io.h>
#endif

namespace {

using namespace viewer;
const char title[] = "Splat Workbench";

struct Options {
    std::string file, screenshot, colmap_project;
    bool smoke = false, reduce = false;
};

void startup_error(const std::string &message, bool smoke) {
    std::cerr << message << '\n';
#ifdef _WIN32
    // Explorer launches the GUI without a console. Automated tests must never block on a dialog.
    if (!smoke) MessageBoxW(nullptr, hg::utf8_to_wchar(message).c_str(), L"Splat Workbench", MB_OK | MB_ICONERROR);
#else
    (void)smoke;
#endif
}

std::string asset_directory() {
    const auto directory = application_directory();
    if (directory.empty()) return {};
#ifdef __APPLE__
    return hg::PathJoin(directory, "../Resources/assets_compiled");
#else
    return hg::PathJoin(directory, "assets_compiled");
#endif
}

std::string reducer_path(const std::string &assets) {
#ifdef __APPLE__
    return hg::PathJoin(assets, "../../Helpers/gauss_simplify");
#else
    return hg::PathJoin(assets, "../tools/gauss_simplify.exe");
#endif
}

void save_dialog(Document &doc, bool ply) {
    const std::string ext = ply ? ".ply" : ".hgs";
    std::string output = hg::GetFileName(doc.path) + "-" +
        (doc.show_result ? std::to_string(doc.selected()->count) : "original") + ext;
    if (!hg::SaveFileDialog("Export Gaussian Splat", {{ply ? "Gaussian PLY" : "HARFANG HGS2", "*" + ext}}, output))
        return;
    if (!hg::HasFileExtension(hg::CutFilePath(output))) output += ext;
    if (!hg::ends_with(output, ext, hg::insensitive)) {
        doc.error = "Use the " + ext + " extension for the selected format.";
        return;
    }
    doc.export_as(output);
}

float display_scale(hg::Window *window) {
    return std::max(1.f, hg::GetWindowContentScale(window).x);
}

void load_font(ImGuiIO &io, hg::Data &font, float scale) {
    io.Fonts->Clear();
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(font.GetData(), int(font.GetSize()), std::round(15 * scale), &config);
}

// The window callback borrows its strings. Defer document changes until the next frame.
std::string dropped_file;
void on_drop(const hg::Window *, int count, const char **files) {
    if (count > 0) dropped_file = files[0];
}

struct CameraDrag {
    hg::Mouse mouse;
    int button = -1, x = 0, y = 0;
    bool restore_pending = false;
    bool click_pending = false;

    bool active() const { return button >= 0; }

    void release(bool completed = false) {
        if (!completed) click_pending = false;
        if (!active() && !restore_pending) return;
        button = -1;
        // GLFW frees the cursor on blur. HARFANG can restore normal mode
        // only once the window has focus again.
        restore_pending = !hg::GetWindowInFocus();
        if (!restore_pending) hg::ShowCursor();
    }

    hg::MouseState read(bool focused) {
        if (!focused || restore_pending) release();
        mouse.Update();
        if (!active()) return mouse.GetState();
        // ImGui sees a stationary pointer through the release frame. Only
        // the camera consumes relative motion and scrolling during a drag.
        // A quick drag followed by a click looks like a double-click to ImGui.
        if (std::hypot(mouse.X() - x, mouse.Y() - y) >= ImGui::GetIO().MouseDragThreshold)
            click_pending = false;
        if (!mouse.Down(button)) release(true);
        hg::MouseState pointer{};
        pointer.x = x;
        pointer.y = y;
        return pointer;
    }

    void begin(bool fly) {
        if (mouse.Pressed(hg::MB_0)) button = hg::MB_0;
        else if (mouse.Pressed(hg::MB_1)) button = hg::MB_1;
        else if (!fly && mouse.Pressed(hg::MB_2)) button = hg::MB_2;
        else return;
        click_pending = button == hg::MB_0;
        x = mouse.X();
        y = mouse.Y();
        hg::DisableCursor();
    }
};

void navigate(Camera &camera, const hg::iRect &rect, CameraDrag &drag, const hg::Vec2 &mouse_scale,
        const hg::KeyboardState &keys, bool active, float seconds, bool inertia, float dpi) {
    const auto &io = ImGui::GetIO();
    const float x = io.MousePos.x - rect.sx, y = io.MousePos.y - rect.sy;
    const float w = float(hg::GetWidth(rect)), h = float(hg::GetHeight(rect));
    const bool fly = camera.motion.flying();
    const bool in_view = !io.WantCaptureMouse && x >= 0 && y >= 0 && x < w && y < h;
    const bool keyboard_busy = io.WantCaptureKeyboard || io.WantTextInput || ImGui::IsAnyItemActive() ||
        io.KeyCtrl || io.KeyAlt || io.KeySuper;
    if (!active || (fly && keyboard_busy) || (!fly && !in_view && !drag.active())) {
        drag.release();
        camera.motion.interrupt();
        return;
    }
    if (!drag.active()) {
        if (!in_view) drag.click_pending = false;
        else if (drag.click_pending && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            drag.click_pending = false;
            camera.frame(w / h, true);
            return;
        } else {
            drag.begin(fly);
        }
    }
    const float dx = drag.active() ? drag.mouse.DtX() * mouse_scale.x : 0.f;
    const float dy = drag.active() ? -drag.mouse.DtY() * mouse_scale.y : 0.f;
    const float wheel = (in_view || drag.active()) ? drag.mouse.WheelDelta() : 0.f;
    const bool rotate = drag.active() && (fly || drag.button == hg::MB_0);
    Gesture input{camera.colmap_view ? w - x : x, y, camera.colmap_view ? -dx : dx, dy, wheel,
        w, h, rotate, drag.active() && !rotate};
    if (fly) input.move = fly_movement(keys, camera.colmap_view);
    else if (camera.motion.orbit_mode() == OrbitMode::trackball) {
        draw_trackball_guide(rect, input, dpi);
        if (rotate) input.anchor_orbit();
    }
    camera.motion.update(camera.orbit, input, seconds, inertia, camera.fov);
}

std::string render_error(const hg::SceneGaussianSplatRenderContext &context) {
    if (!context.diagnostics.empty()) return context.diagnostics.front();
    if (context.result.ok) return {};
    if (context.mode == hg::GSDM_Native && context.native_attempted && !hg::IsValid(context.renderer)) {
        if (!hg::GetComputeCaps().supported)
            return "This GPU lacks the compute features required for Gaussian splats. "
                   "Choose Points (debug) in the Inspector to preview the capture.";
        return "Cannot load the Gaussian shaders in assets_compiled/core/gaussian_splatting. "
               "Rebuild viewer_assets and reinstall the application. "
               "Choose Points (debug) in the Inspector for a preview.";
    }
    return context.result.message;
}

int run(hg::Window *window, const Options &options, const std::string &assets) {
    auto font = hg::AssetToData("fonts/Roboto-Regular.ttf");
    const auto program = hg::LoadProgramFromAssets("core/shader/imgui");
    const auto image_program = hg::LoadProgramFromAssets("core/shader/imgui_image");
    if (!font.GetSize() || !bgfx::isValid(program) || !bgfx::isValid(image_program)) {
        startup_error("Missing UI font or compiled ImGui shaders in " + assets + ". Rebuild viewer_assets.", options.smoke);
        if (bgfx::isValid(program)) bgfx::destroy(program);
        if (bgfx::isValid(image_program)) bgfx::destroy(image_program);
        return 1;
    }

    Interface ui;
    hg::ImGuiInit(15, program, image_program, [&](ImGuiIO &io) { load_font(io, font, display_scale(window)); });
    ui.set_scale(display_scale(window));
    auto pipeline = hg::CreateForwardPipeline();
    auto context = hg::CreateSceneGaussianSplatRenderContextFromAssets("core/gaussian_splatting");
    Document doc(reducer_path(assets));
    const auto sample = hg::PathJoin(assets, "samples/plant.hgs");
    std::string pending = options.file.empty() ? sample : options.file;
    auto pending_project = options.colmap_project;
    hg::SetWindowDropCallback(window, on_drop);
    CameraDrag drag;
    hg::Keyboard keyboard;
    int width = 0, height = 0, frames = 0;
    bool quit = false, smoke_failed = false;
    int result = options.smoke ? 1 : 0;
    hg::reset_clock();

    while (!quit && hg::IsWindowOpen(window)) {
        hg::UpdateWindow(window);
        int w, h, client_w, client_h;
        if (!hg::GetWindowFrameBufferSize(window, w, h) || w < 1 || h < 1 ||
            !hg::GetWindowClientSize(window, client_w, client_h) || client_w < 1 || client_h < 1) {
            drag.release();
            if (doc.original) doc.original->camera.motion.interrupt();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }
        hg::RenderResetToWindow(window, width, height, BGFX_RESET_VSYNC);
        const float scale = display_scale(window);
        if (scale != ui.dpi) {
            load_font(ImGui::GetIO(), font, scale);
            hg::ImGuiCreateFontTexture();
            ui.set_scale(scale);
        }

        if (!dropped_file.empty()) {
            if (!doc.busy() && doc.error.empty() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
                pending = dropped_file;
            dropped_file.clear();
        }
        if (!pending.empty()) {
            doc.open(pending, pending_project);
            pending_project.clear();
            pending.clear();
        }
        const auto completed = doc.poll(float(w) / h);
        const bool loaded = completed == Operation::opening;
        if (loaded) {
            hg::SetWindowTitle(window, hg::CutFilePath(doc.path) + " - " + title);
            if (options.reduce) {
                doc.recipe.max_splats = 50000;
                doc.optimize();
            }
        }
        if (options.smoke && !doc.error.empty() && !smoke_failed) {
            std::cerr << doc.error << '\n';
            smoke_failed = true;
        }
        if (options.reduce && doc.optimized) {
            // Exercise both independent resource caches from a shared view.
            doc.show_result = frames != 1 && frames != 2;
            if (doc.optimized->count > doc.applied.target(doc.original->count) ||
                doc.optimized->degree != doc.original->degree) smoke_failed = true;
        }

        const bool focused = hg::WindowHasFocus(window);
        const auto pointer = drag.read(focused);
        const hg::Vec2 mouse_scale{float(w) / client_w, float(h) / client_h};
        keyboard.Update();
        const auto elapsed = hg::tick_clock();
        const auto dt = std::max<hg::time_ns>(1, std::min(elapsed, hg::time_from_ms(100)));
        hg::ImGuiBeginFrame(w, h, dt, pointer, keyboard.GetState(), mouse_scale);
        auto action = ui.draw(doc, context);
        const auto &io = ImGui::GetIO();
        const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
        if (focused && !popup && !io.WantCaptureKeyboard && !io.WantTextInput) {
            if (!doc.busy() && (io.KeyCtrl || io.KeySuper) && keyboard.Pressed(hg::K_O)) action = Action::open;
            if (doc.optimized && !doc.training() && !io.KeyCtrl && !io.KeySuper && keyboard.Pressed(hg::K_C)) doc.show_result = !doc.show_result;
            if (keyboard.Pressed(hg::K_F)) action = Action::frame;
            if (keyboard.Pressed(hg::K_R)) action = Action::reset;
            if (!io.KeyCtrl && !io.KeyAlt && !io.KeySuper && keyboard.Pressed(hg::K_V)) action = Action::toggle_fly;
            if (!io.KeyCtrl && !io.KeyAlt && !io.KeySuper && keyboard.Pressed(hg::K_I)) ui.inertia = !ui.inertia;
        }
        const bool can_navigate = focused && !popup && action == Action::none && !loaded &&
            doc.error.empty() && !keyboard.Down(hg::K_Escape);
        if (!can_navigate) drag.release(); // before entering any native file dialog
        if (action == Action::open) {
            std::string path;
            if (hg::OpenFileDialog("Open Gaussian Splat", {{"Gaussian splats", "*.hgs;*.ply;*.splat;*.spz"}}, path))
                pending = path;
        } else if (action == Action::locate_trainer) {
            std::string file;
#ifdef _WIN32
            const std::string pattern = "*.exe";
#else
            const std::string pattern = "*";
#endif
            if (hg::OpenFileDialog("Locate OpenSplat", {{"OpenSplat", pattern}}, file)) {
                ui.training.request.executable = file;
                ui.training.refresh = ui.training.reprobe = true;
            }
        } else if (action == Action::project_folder) {
            auto &r = ui.training.request;
            std::string folder;
            if (hg::OpenFolderDialog("Choose a reconstruction", folder, r.project)) {
                r.project = folder;
                r.layout = Layout::automatic;
                r.destination = folder + "-opensplat.ply";
                ui.training.refresh = ui.training.reprobe = true;
            }
        } else if (action == Action::training_output || action == Action::recover_output) {
            auto &r = ui.training.request;
            std::string file = r.destination.empty() ? "result.ply" : hg::CutFilePath(r.destination);
            if (hg::SaveFileDialog("Save OpenSplat PLY", {{"Gaussian PLY", "*.ply"}}, file, hg::GetFilePath(r.destination))) {
                if (!hg::HasFileExtension(hg::CutFilePath(file))) file += ".ply";
                if (action == Action::recover_output) doc.save_recovered(file);
                else {
                    r.destination = file;
                    ui.training.refresh = true;
                }
            }
        } else if (action == Action::sample) {
            pending = sample;
        } else if (action == Action::close) {
            doc.close();
            hg::SetWindowTitle(window, title);
        } else if (action == Action::optimize) {
            doc.optimize();
        } else if (action == Action::export_ply || action == Action::export_hgs) {
            save_dialog(doc, action == Action::export_ply);
        } else if (action == Action::quit) {
            quit = true;
        }

        Capture *capture = doc.selected();
        bgfx::ViewId next = 0;
        const auto rect = ui.viewport;
        const float gray = ui.background;
        if (capture && hg::GetWidth(rect) > 0 && hg::GetHeight(rect) > 0) {
            const float aspect = float(hg::GetWidth(rect)) / hg::GetHeight(rect);
            auto &camera = doc.original->camera;
            if (doc.show_result) capture->splat.SetOpacity(doc.original->splat.GetOpacity());
            if (loaded && doc.has_training_view) doc.training_view();
            else if (loaded || action == Action::reset || action == Action::frame)
                camera.frame(aspect, action != Action::frame);
            else if (action == Action::toggle_fly) camera.motion.toggle_fly(camera.orbit);
            if (options.smoke) {
                if (frames == 5 && !options.screenshot.empty()) {
                    const float width = float(hg::GetWidth(rect)), height = float(hg::GetHeight(rect));
                    Gesture hover{width * .5f, height * .5f, 0, 0, 0, width, height, false, false};
                    hover.x += hover.trackball_radius();
                    draw_trackball_guide(rect, hover, ui.dpi);
                }
                if (frames == 10) camera.motion.set_orbit(camera.orbit, OrbitMode::turntable_y);
                if (frames == 13) camera.motion.toggle_fly(camera.orbit);
                const bool rotating = frames == 6 || frames == 7 || frames >= 13;
                camera.motion.update(camera.orbit, {320, 180, 35, 18, frames == 9 ? 1.f : 0.f,
                    640, 360, rotating, false, frames >= 13 ? hg::Vec3::Front : hg::Vec3::Zero},
                    1.f / 60.f, ui.inertia, vertical_fov);
                if (frames == 11) camera.frame(aspect, true);
                context.mode = frames == 12 ? hg::GSDM_Points : hg::GSDM_Native;
            } else {
                navigate(camera, rect, drag, mouse_scale, keyboard.GetState(), can_navigate, hg::time_to_sec_f(elapsed), ui.inertia, ui.dpi);
            }

            capture->scene.canvas.color = {gray, gray, gray};
            capture->scene.Update(dt);
            hg::SceneForwardPipelinePassViewId passes{};
            hg::SubmitSceneToPipeline(next, capture->scene, rect, camera.view(aspect), pipeline,
                capture->resources, passes, context);
            const auto message = render_error(context);
            if (!message.empty()) {
                if (frames == 0 || loaded) std::cerr << message << '\n';
                ImGui::SetNextWindowPos({16 * scale, rect.sy + 16 * scale});
                ImGui::SetNextWindowSize({std::min(460 * scale, float(rect.ex) - 16 * scale), 0});
                ImGui::Begin("Rendering error", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
                ImGui::TextWrapped("%s", message.c_str());
                ImGui::End();
            }
            if (options.smoke && !smoke_failed) {
                const bool valid_count = context.mode == hg::GSDM_Points
                    ? context.result.count > 0 && context.result.count <= context.preview_max_points
                    : context.result.count == capture->count && context.result.gpu_bytes > 0;
                if (!context.result.ok || !message.empty() || !valid_count) {
                    std::cerr << "Smoke test failed to submit the capture at frame " << frames << ".\n";
                    smoke_failed = true;
                }
            }
        } else {
            drag.release();
            if (doc.original) doc.original->camera.motion.interrupt();
            hg::SetView2D(next, 0, 0, w, h, 0, 1, BGFX_CLEAR_COLOR, {gray, gray, gray});
            bgfx::touch(next++);
        }
        bgfx::setViewClear(next, BGFX_CLEAR_NONE);
        hg::ImGuiEndFrame(next);
        if (frames == 5 && !options.screenshot.empty() && !doc.busy())
            bgfx::requestScreenShot(BGFX_INVALID_HANDLE, options.screenshot.c_str());
        bgfx::frame();
        hg::EndProfilerFrame();
        if (doc.busy()) continue;
        ++frames;
        if (options.smoke) {
            if (smoke_failed && (options.screenshot.empty() || frames >= 8)) break;
            if (frames == 9) hg::SetWindowClientSize(window, 900, 600);
            if (frames == 16) {
                if (!capture || (options.reduce && !doc.optimized) || client_w != 900 || client_h != 600) {
                    std::cerr << "Smoke test failed to resize the window with an active capture.\n";
                    break;
                }
                std::cout << "Forward smoke test: " << context.result.count << " splats, "
                          << w << "x" << h << " framebuffer, " << client_w << "x" << client_h << " client\n";
                result = 0;
                quit = true;
            }
        }
    }

    drag.release();
    hg::DestroySceneGaussianSplatRenderContext(context);
    doc.close();
    hg::DestroyForwardPipeline(pipeline);
    hg::ImGuiShutdown();
    return result;
}

int launch(const std::vector<std::string> &args) {
    if (!args.empty() && args[0].find("--train") == 0) {
        const auto assets = asset_directory();
        return train_cli(args, assets, reducer_path(assets));
    }
    if (args.size() == 1 && args[0] == "--check-bundled-trainer") {
        std::atomic<bool> stop{false};
        const auto tool = probe_trainer({}, stop);
        if (!tool.bundled || !tool.error.empty()) {
            std::cerr << "Bundled OpenSplat probe failed: " << tool.path << " " << tool.error << "\n";
            return 1;
        }
        try {
            check_options(tool, {});
        } catch (const std::exception &error) {
            std::cerr << error.what() << "\n";
            return 1;
        }
        std::cout << tool.path << " " << tool.version << "\n";
        return 0;
    }
    if (!args.empty() && args[0].find("--render") == 0)
        return render_cli(args, asset_directory());
    Options options;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto &arg = args[i];
        if (arg == "--smoke") options.smoke = true;
        else if (arg == "--smoke-reduce") options.smoke = options.reduce = true;
        else if (arg == "--screenshot" && i + 1 < args.size()) options.screenshot = args[++i];
        else if (arg == "--colmap-view" && i + 1 < args.size()) options.colmap_project = args[++i];
        else if (!arg.empty() && arg.front() != '-' && options.file.empty()) options.file = arg;
        else {
            std::cerr << "Usage: splat-workbench [file.hgs|.ply|.splat|.spz] [--colmap-view project] [--smoke|--smoke-reduce] [--screenshot output-stem]\n"
                         "       splat-workbench --render job.json | --render - | --render-json JSON | --render-example\n"
                         "       splat-workbench --train job.json | --train - | --train-json JSON | --train-example | --train-schema\n"
                         "       splat-workbench --check-bundled-trainer\n";
            return arg == "--help" ? 0 : 2;
        }
    }
    // Window initialization can switch the working directory to the app bundle.
    if (!options.colmap_project.empty() && options.file.empty()) return 2;
    for (auto *path : {&options.file, &options.screenshot, &options.colmap_project})
        if (!path->empty() && !hg::IsPathAbsolute(*path))
            *path = hg::PathJoin(hg::GetCurrentWorkingDirectory(), *path);
    const auto assets = asset_directory();
    if (assets.empty() || !hg::AddAssetsFolder(assets.c_str())) {
        startup_error("Cannot mount compiled assets at " + assets + ". Rebuild viewer_assets.", options.smoke);
        return 1;
    }
    hg::InitPlatform();
    hg::SetHiDPIMode(hg::HDPIM_Enabled);
    hg::WindowSystemInit();
    hg::InputInit();
    auto window = hg::RenderInit(title, 1200, 780, HG_DEFAULT_RENDERER_TYPE, BGFX_RESET_VSYNC);
    int status = 1;
    if (window) {
        status = run(window, options, assets);
        hg::RenderShutdown();
        hg::DestroyWindow(window);
    } else {
        startup_error("Could not open a window with the " HG_GRAPHIC_API " renderer.", options.smoke);
    }
    hg::InputShutdown();
    hg::WindowSystemShutdown();
    hg::RemoveAssetsFolder(assets.c_str());
    return status;
}

} // namespace

#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!wide) return 2;
    std::vector<std::string> args;
    for (int i = 1; i < count; ++i) args.push_back(hg::wchar_to_utf8(wide[i]));
    LocalFree(wide);
    // Keep pipes supplied by a caller such as Codex. GUI executables may lack a console.
    if (!args.empty() && (args[0].find("--render") == 0 || args[0].find("--train") == 0 || args[0] == "--help" ||
            args[0] == "--check-bundled-trainer") && AttachConsole(ATTACH_PARENT_PROCESS)) {
        if (_fileno(stdin) < 0) std::freopen("CONIN$", "r", stdin);
        if (_fileno(stdout) < 0) std::freopen("CONOUT$", "w", stdout);
        if (_fileno(stderr) < 0) std::freopen("CONOUT$", "w", stderr);
    }
    return launch(args);
}
#else
int main(int argc, char **argv) {
    return launch(std::vector<std::string>(argv + 1, argv + argc));
}
#endif
