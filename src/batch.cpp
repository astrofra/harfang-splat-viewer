#include "render_job.h"
#include "document.h"
#include "video.h"
#include "work_directory.h"

#include <engine/assets.h>
#include <engine/picture.h>
#include <engine/scene_forward_pipeline.h>
#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/log.h>
#include <foundation/path_tools.h>
#include <foundation/profiler.h>
#include <platform/platform.h>
#include <platform/window_system.h>
#include <json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace viewer {
namespace {

using Json = nlohmann::json;

Json xyz(const hg::Vec3 &v) { return {v.x, v.y, v.z}; }

void emit(Json value) {
    std::cout << value.dump(-1, ' ', false, Json::error_handler_t::replace) << std::endl;
}

struct Session {
    hg::Window *window = nullptr;
    std::string assets;
    bool initialized = false, rendering = false;

    void start(const std::string &directory) {
        hg::set_log_hook([](const char *msg, int level, const char *, void *) {
            if (level & (hg::LL_Warning | hg::LL_Error)) std::cerr << msg << '\n';
        }, nullptr);
        if (directory.empty() || !hg::AddAssetsFolder(directory.c_str()))
            throw std::runtime_error("Cannot mount the viewer's compiled assets.");
        assets = directory;
        hg::InitPlatform();
        hg::WindowSystemInit();
        initialized = true;
        window = hg::NewWindow(64, 64, 32, hg::WV_Hidden);
        if (!window || !hg::RenderInit(window, HG_DEFAULT_RENDERER_TYPE))
            throw std::runtime_error("Cannot start the hidden GPU renderer. Check your graphics session.");
        rendering = true;
    }

    ~Session() {
        if (rendering) hg::RenderShutdown();
        if (window) hg::DestroyWindow(window);
        if (initialized) {
            hg::WindowSystemShutdown();
        }
        if (!assets.empty()) hg::RemoveAssetsFolder(assets.c_str());
    }
};

struct Renderer {
    hg::ForwardPipeline pipeline = hg::CreateForwardPipeline();
    hg::SceneGaussianSplatRenderContext context = hg::CreateSceneGaussianSplatRenderContextFromAssets("core/gaussian_splatting");
    hg::FrameBuffer target;
    bgfx::TextureHandle readback = BGFX_INVALID_HANDLE;
    std::vector<uint8_t> pixels;

    void init(const RenderJob &job) {
        const auto *caps = bgfx::getCaps();
        const uint64_t required = BGFX_CAPS_TEXTURE_BLIT | BGFX_CAPS_TEXTURE_READ_BACK;
        const auto format = bgfx::TextureFormat::RGBA8;
        if ((caps->supported & required) != required || std::max(job.width, job.height) > int(caps->limits.maxTextureSize)
            || !(caps->formats[format] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER))
            throw std::runtime_error("This GPU cannot read back the requested RGBA8 framebuffer.");
        target = hg::CreateFrameBuffer(job.width, job.height, format, bgfx::TextureFormat::D32F, 1, "Render job");
        readback = bgfx::createTexture2D(uint16_t(job.width), uint16_t(job.height), false, 1, format,
            BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
        if (!bgfx::isValid(target.handle) || !bgfx::isValid(readback))
            throw std::runtime_error("Cannot allocate the offscreen render target.");
        pixels.resize(size_t(job.width) * job.height * 4);
    }

    void render(const RenderJob &job, Capture &capture, const FrameCamera &camera) {
        bgfx::ViewId view = 0;
        hg::SceneForwardPipelinePassViewId passes{};
        capture.scene.Update(hg::time_from_sec_f(1.f / job.fps));
        hg::SubmitSceneToPipeline(view, capture.scene, {0, 0, job.width, job.height}, camera.view(job.aspect()),
            pipeline, capture.resources, passes, context, target.handle);
        if (!context.diagnostics.empty()) throw std::runtime_error(context.diagnostics.front());
        if (!context.result.ok) throw std::runtime_error("Gaussian rendering failed. " + context.result.message);
        bgfx::blit(view, readback, 0, 0, hg::GetColorTexture(target).handle);
        const uint32_t ready = bgfx::readTexture(readback, pixels.data());
        if (ready == UINT32_MAX) throw std::runtime_error("GPU readback failed.");
        // Offline cadence is controlled by the job. Never recycle storage until bgfx is done.
        while (int32_t(bgfx::frame() - ready) < 0) {}
        hg::EndProfilerFrame();
    }

    ~Renderer() {
        if (bgfx::isValid(readback)) bgfx::destroy(readback);
        if (bgfx::isValid(target.handle)) hg::DestroyFrameBuffer(target);
        hg::DestroySceneGaussianSplatRenderContext(context);
        hg::DestroyForwardPipeline(pipeline);
    }
};

Json describe_frame(const RenderJob &job, Renderer &renderer, const FrameCamera &camera, int index) {
    int left = job.width, right = 0, top = job.height, bottom = 0, visible = 0, bg[3];
    for (int c = 0; c < 3; ++c) bg[c] = int(std::round(job.background[c] * 255));
    auto *p = renderer.pixels.data();
    for (int y = 0; y < job.height; ++y) {
        for (int x = 0; x < job.width; ++x, p += 4) {
            p[3] = 255;
            if (std::abs(p[0] - bg[0]) <= 3 && std::abs(p[1] - bg[1]) <= 3 && std::abs(p[2] - bg[2]) <= 3) continue;
            ++visible;
            left = std::min(left, x);
            right = std::max(right, x + 1);
            top = std::min(top, y);
            bottom = y + 1;
        }
    }
    Json bounds = nullptr;
    if (visible) bounds = {left, top, right, bottom};
    return {{"frame", index}, {"eye", xyz(camera.eye)}, {"target", xyz(camera.target)}, {"fov", camera.fov},
        {"clip", {camera.near_z, camera.far_z}}, {"submitted", renderer.context.result.count},
        {"foreground_pixels", visible}, {"bounds_px", bounds}};
}

void save_png(const std::string &path, const RenderJob &job, Renderer &renderer) {
    const auto pic = hg::MakePictureView(renderer.pixels.data(), uint16_t(job.width), uint16_t(job.height), hg::PF_RGBA32);
    if (!hg::SavePNG(pic, path.c_str())) throw std::runtime_error("Cannot write PNG: " + path);
    // The SDK's PNG write callback cannot report a short write to the encoder.
    hg::ScopedFile file(hg::Open(path.c_str(), true));
    char end[8];
    if (!file || hg::GetSize(file) < 8 || !hg::Seek(file, -8, hg::SM_End) ||
        hg::Read(file, end, sizeof(end)) != sizeof(end) || std::string(end, 4) != "IEND")
        throw std::runtime_error("Incomplete PNG. Check available disk space.");
}

Json render_job(const RenderJob &job, const std::string &assets, const std::atomic<bool> *cancel = nullptr) {
    if (hg::Exists(job.output.c_str())) throw std::runtime_error("Output already exists: " + job.output);
    const auto parent = hg::GetFilePath(job.output);
    if (!hg::IsDir(parent.c_str())) throw std::runtime_error("Output parent does not exist: " + parent);
    WorkDirectory stage(parent);
    Session session;
    session.start(assets);
    Document doc("");
    doc.open(job.input == "@houseplant" ? hg::PathJoin(assets, "samples/plant.hgs") : job.input);
    while (doc.busy()) {
        doc.poll(job.aspect());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if (!doc.original) throw std::runtime_error("Cannot load input. " + doc.error);
    auto &capture = *doc.original;
    capture.scene.canvas.color = {job.background.x, job.background.y, job.background.z};
    for (const auto &shot : job.shots)
        for (int i = 0; i < shot.frames; ++i) frame_camera(shot, i, capture.camera, job.aspect());

    Renderer renderer;
    renderer.init(job);
    Json report = {{"ok", true}, {"version", 1}, {"input", job.input}, {"width", job.width}, {"height", job.height},
        {"fps", job.fps}, {"background", xyz(job.background)}, {"renderer", bgfx::getRendererName(bgfx::getRendererType())},
        {"capture", {{"splats", capture.count}, {"source_splats", capture.source_count}, {"sh_degree", capture.degree},
            {"center", xyz(capture.camera.center)}, {"radius", capture.camera.radius}}},
        {"manifest", hg::PathJoin(job.output, "manifest.json")}, {"outputs", Json::array()}};
    Json details = Json::object();
    for (const auto &s : job.shots) {
        set_display(renderer.context, s.mode);
        const bool sequence = s.type == "sequence", video = s.type == "video";
        const std::string relative = s.name + (sequence ? "/%06d.png" : video ? ".mp4" : ".png");
        if (sequence && !hg::MkDir(stage.file(s.name).c_str(), 0700))
            throw std::runtime_error("Cannot create image sequence folder.");
        std::unique_ptr<Video> encoder;
        if (video) encoder = std::make_unique<Video>(stage.file(relative), job.width, job.height, job.fps);
        int blank = 0;
        for (int i = 0; i < s.frames; ++i) {
            if (cancel && *cancel) throw std::runtime_error("Canceled.");
            hg::UpdateWindow(session.window);
            const auto pose = frame_camera(s, i, capture.camera, job.aspect());
            renderer.render(job, capture, pose);
            auto info = describe_frame(job, renderer, pose, i);
            if (pose.lens.intrinsics[0] > 0) info["intrinsics"] = pose.lens.intrinsics;
            if (pose.lens.flip_x) info["flip_x"] = true;
            if (pose.lens.up != hg::Vec3(0, 1, 0)) info["up"] = xyz(pose.lens.up);
            if (info["bounds_px"].is_null()) ++blank;
            info["time_seconds"] = double(i) / job.fps;
            if (video) encoder->write_frame(renderer.pixels.data(), renderer.pixels.size());
            else {
                char number[16];
                std::snprintf(number, sizeof(number), "%06d.png", i);
                const auto image = sequence ? s.name + "/" + number : relative;
                save_png(stage.file(image), job, renderer);
                info["path"] = hg::PathJoin(job.output, image);
            }
            details[s.name].push_back(std::move(info));
        }
        if (video) encoder->finish();
        report["outputs"].push_back({{"name", s.name}, {"type", s.type}, {"mode", display_name(s.mode)},
            {"path", hg::PathJoin(job.output, relative)}, {"frames", s.frames}, {"blank_frames", blank}});
    }
    report["frames"] = std::move(details);
    const std::string manifest = report.dump(2) + "\n";
    report.erase("frames");
    const auto path = stage.file("manifest.json");
    if (!hg::StringToFile(path.c_str(), manifest.c_str()) || hg::GetFileInfo(path.c_str()).size != manifest.size())
        throw std::runtime_error("Cannot save the render manifest.");
    if (!publish(stage.path, job.output)) throw std::runtime_error("Cannot publish render directory: " + job.output);
    stage.path.clear();
    return report;
}

} // namespace

void render_batch(const RenderJob &job, const std::string &assets, const std::atomic<bool> &cancel) {
    render_job(job, assets, &cancel);
}

int render_cli(const std::vector<std::string> &args, const std::string &assets) {
    try {
        if (args[0] == "--render-example" && args.size() == 1) {
            emit({{"input", "@houseplant"}, {"output_dir", "inspection"}, {"width", 960}, {"height", 720},
                {"shots", {{{"name", "front"}}, {{"name", "depth"}, {"mode", "depth"}}}}});
            return 0;
        }
        if (args.size() != 2 || (args[0] != "--render" && args[0] != "--render-json"))
            throw std::invalid_argument("Usage: --render job.json | --render - | --render-json JSON | --render-example");
        std::string base = hg::GetCurrentWorkingDirectory(), source;
        if (args[0] == "--render-json") source = args[1];
        else if (args[1] == "-") source.assign(std::istreambuf_iterator<char>(std::cin), {});
        else {
            const auto path = hg::GetAbsolutePath(args[1]);
            if (path.empty() || !hg::IsFile(path.c_str())) throw std::runtime_error("Cannot open job: " + args[1]);
            base = hg::GetFilePath(path);
            source = hg::FileToString(path.c_str(), true);
        }
        const auto job = parse_job(source, base);
        emit(render_job(job, assets));
        return 0;
    } catch (const Json::exception &error) {
        emit({{"ok", false}, {"error", error.what()}});
        return 2;
    } catch (const std::invalid_argument &error) {
        emit({{"ok", false}, {"error", error.what()}});
        return 2;
    } catch (const std::exception &error) {
        emit({{"ok", false}, {"error", error.what()}});
        return 1;
    }
}

} // namespace viewer
