#include "render_job.h"

#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace viewer {
namespace {

using Json = nlohmann::json;

void require(bool condition, const std::string &message) {
    if (!condition) throw std::invalid_argument(message);
}

void fields(const Json &object, std::initializer_list<std::string> allowed) {
    require(object.is_object(), "Expected a JSON object.");
    for (auto it = object.begin(); it != object.end(); ++it)
        require(std::find(allowed.begin(), allowed.end(), it.key()) != allowed.end(), "Unknown field: " + it.key());
}

int integer(const Json &object, const char *key, int fallback, int low, int high) {
    if (!object.contains(key)) return fallback;
    const auto &v = object.at(key);
    require(v.is_number_integer() && v >= low && v <= high,
        std::string(key) + " must be an integer in " + std::to_string(low) + ".." + std::to_string(high) + ".");
    return v.get<int>();
}

float number(const Json &v, const std::string &key) {
    require(v.is_number() && std::isfinite(v.get<float>()), key + " must contain finite numbers.");
    return v.get<float>();
}

float scalar(const Json &object, const char *key, float fallback) {
    return object.contains(key) ? number(object.at(key), key) : fallback;
}

hg::Vec3 triple(const Json &object, const char *key) {
    const auto &v = object.at(key);
    require(v.is_array() && v.size() == 3, std::string(key) + " must have three numbers.");
    return {number(v[0], key), number(v[1], key), number(v[2], key)};
}

std::string text(const Json &object, const char *key, const std::string &fallback = {}) {
    if (!object.contains(key) && !fallback.empty()) return fallback;
    require(object.contains(key) && object.at(key).is_string(), std::string("Expected string field: ") + key);
    auto value = object.at(key).get<std::string>();
    require(!value.empty() && value.find('\0') == std::string::npos, std::string("Invalid value for ") + key);
    return value;
}

Pose parse_pose(const Json &value, int frames, bool keyed) {
    fields(value, {"frame", "target", "eye", "yaw", "pitch", "distance", "zoom", "fov", "up", "flip_x", "intrinsics"});
    Pose p;
    require(value.contains("frame") == keyed, "Only keyframe arrays require a frame on every pose.");
    p.frame = integer(value, "frame", 0, 0, frames - 1);
    p.fov = scalar(value, "fov", 60);
    require(p.fov >= 5 && p.fov <= 150, "fov must be between 5 and 150 degrees.");
    p.centered = !value.contains("target");
    if (!p.centered) p.target = triple(value, "target");
    p.look_at = value.contains("eye");
    if (value.contains("up") || value.contains("flip_x") || value.contains("intrinsics")) {
        require(!keyed && p.look_at && !p.centered, "Lens overrides require a static eye and target.");
        if (value.contains("up")) p.lens.up = triple(value, "up");
        if (value.contains("flip_x")) {
            require(value.at("flip_x").is_boolean(), "flip_x must be boolean.");
            p.lens.flip_x = value.at("flip_x").get<bool>();
        }
        if (value.contains("intrinsics")) {
            const auto &k = value.at("intrinsics");
            require(!value.contains("fov") && k.is_array() && k.size() == 4,
                "Use normalized [fx/width, fy/height, cx/width, cy/height] instead of fov.");
            for (int i = 0; i < 4; ++i) p.lens.intrinsics[i] = number(k[i], "intrinsics");
            require(k[0] > 0 && k[1] > 0, "Focal lengths must be positive.");
            p.fov = 360.f / hg::Pi * std::atan(.5f / p.lens.intrinsics[1]);
        }
    }
    if (p.look_at) {
        require(!value.contains("yaw") && !value.contains("pitch") && !value.contains("zoom") &&
            !value.contains("distance"), "An explicit eye cannot be combined with orbit controls.");
        p.eye = triple(value, "eye");
    } else {
        p.yaw = scalar(value, "yaw", 0);
        p.pitch = scalar(value, "pitch", 0);
        require(std::abs(p.pitch) <= 89, "pitch must be in -89..89 degrees.");
        p.zoom = scalar(value, "zoom", 1);
        require(p.zoom > 0, "zoom must be positive.");
        if (value.contains("distance")) {
            p.distance = scalar(value, "distance", 0);
            require(p.distance > 0 && !value.contains("zoom"), "Use a positive distance or zoom, never both.");
        }
    }
    return p;
}

void set_clip(Shot &s, const Json &clip) {
    require(clip.is_array() && clip.size() == 2, "clip must be [near, far].");
    s.near_z = number(clip[0], "clip");
    s.far_z = number(clip[1], "clip");
    require(s.near_z > 0 && s.far_z > s.near_z, "Require 0 < near < far.");
}

Shot parse_shot(const Json &value, const Shot &defaults) {
    fields(value, {"name", "type", "frames", "mode", "camera", "clip"});
    Shot s = defaults;
    s.name = text(value, "name");
    const auto lower = hg::tolower(s.name);
    require(lower.size() <= 64 && lower.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos,
        "Shot names must use 1 to 64 ASCII letters, numbers, underscores or hyphens.");
    require(lower != "con" && lower != "prn" && lower != "aux" && lower != "nul" &&
        !(lower.size() == 4 && (lower.substr(0, 3) == "com" || lower.substr(0, 3) == "lpt") &&
            lower[3] >= '1' && lower[3] <= '9'), "Reserved filename: " + s.name);
    s.type = text(value, "type", "still");
    require(s.type == "still" || s.type == "sequence" || s.type == "video", "Unknown shot type: " + s.type);
    s.frames = integer(value, "frames", s.type == "still" ? 1 : 0, 1, 100000);
    require(s.frames > 0 && (s.type != "still" || s.frames == 1), "Specify frames for motion. A still has one frame.");
    const auto mode = text(value, "mode", "color");
    for (int i = 0; i <= int(Display::points); ++i)
        if (mode == display_name(Display(i))) s.mode = Display(i);
    require(mode == display_name(s.mode), "Unknown display mode: " + mode);
    if (value.contains("clip")) set_clip(s, value.at("clip"));
    if (!value.contains("camera")) return s;
    s.keys.clear();
    if (value.at("camera").is_array()) {
        for (const auto &key : value.at("camera")) {
            auto p = parse_pose(key, s.frames, true);
            require(s.keys.empty() || (p.frame > s.keys.back().frame && p.look_at == s.keys.back().look_at),
                "Use increasing frame indices and a consistent camera model.");
            s.keys.push_back(p);
        }
        require(!s.keys.empty() && !s.keys.front().frame && s.keys.back().frame == s.frames - 1,
            "The path must cover frame 0 through frames - 1.");
    } else s.keys.push_back(parse_pose(value.at("camera"), s.frames, false));
    return s;
}

} // namespace

RenderJob parse_job(const std::string &source, const std::string &base) {
    const auto json = Json::parse(source);
    fields(json, {"input", "output_dir", "width", "height", "fps", "background", "camera", "clip", "shots"});
    RenderJob job;
    auto absolute = [&](const std::string &path) {
        return hg::IsPathAbsolute(path) ? hg::CleanPath(path) : hg::PathJoin(base, path);
    };
    job.input = text(json, "input");
    if (job.input != "@houseplant") job.input = absolute(job.input);
    job.output = absolute(text(json, "output_dir"));
    job.width = integer(json, "width", job.width, 16, 8192);
    job.height = integer(json, "height", job.height, 16, 8192);
    job.fps = integer(json, "fps", job.fps, 1, 120);
    if (json.contains("background")) {
        job.background = triple(json, "background");
        for (int i = 0; i < 3; ++i)
            require(job.background[i] >= 0 && job.background[i] <= 1, "Background RGB values must be in [0,1].");
    }
    require(json.contains("shots") && json.at("shots").is_array() && !json.at("shots").empty() &&
        json.at("shots").size() <= 128, "Specify 1 to 128 shots.");
    Shot defaults;
    defaults.keys.push_back(json.contains("camera") ? parse_pose(json.at("camera"), 1, false) : Pose{});
    if (json.contains("clip")) set_clip(defaults, json.at("clip"));
    std::set<std::string> names;
    int count = 0;
    for (const auto &item : json.at("shots")) {
        auto s = parse_shot(item, defaults);
        require(names.insert(hg::tolower(s.name)).second, "Duplicate shot: " + s.name);
        require(s.type != "video" || (job.width % 2 == 0 && job.height % 2 == 0), "Video dimensions must be even.");
        count += s.frames;
        require(count <= 100000, "A job can contain at most 100,000 frames.");
        job.shots.push_back(std::move(s));
    }
    return job;
}

FrameCamera frame_camera(const Shot &s, int frame, const Camera &model, float aspect) {
    auto hi = std::lower_bound(s.keys.begin(), s.keys.end(), frame, [](const Pose &p, int i) { return p.frame < i; });
    if (hi == s.keys.end()) hi = s.keys.end() - 1;
    const Pose &b = *hi, &a = hi == s.keys.begin() ? b : *(hi - 1);
    const float t = a.frame == b.frame ? 0.f : float(frame - a.frame) / (b.frame - a.frame);
    const auto mix = [t](auto x, auto y) { return x * (1.f - t) + y * t; };
    const float rad = hg::Pi / 180.f;
    auto distance = [&](const Pose &p) {
        if (p.distance > 0) return p.distance;
        const float half_angle = std::atan(std::tan(p.fov * rad * .5f) * std::min(aspect, 1.f));
        return 1.04f * model.radius / (std::sin(half_angle) * p.zoom);
    };
    FrameCamera c;
    c.lens = a.lens;
    c.target = mix(a.centered ? model.center : a.target, b.centered ? model.center : b.target);
    c.fov = mix(a.fov, b.fov);
    if (a.look_at) c.eye = mix(a.eye, b.eye);
    else {
        const float yaw = mix(a.yaw, b.yaw) * rad, pitch = mix(a.pitch, b.pitch) * rad;
        const hg::Vec3 offset{std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
        c.eye = c.target + offset * mix(distance(a), distance(b));
    }
    const auto direction = c.target - c.eye;
    const float length = hg::Len(direction);
    require(std::isfinite(length) && length > 0 && hg::Len(hg::Cross(direction, c.lens.up)) > length * 1e-6f,
        "Invalid camera direction in " + s.name + " at frame " + std::to_string(frame));
    const float z = hg::Dot(model.center - c.eye, direction / length);
    c.near_z = s.near_z ? s.near_z : std::max(.0005f * model.radius, z - 1.1f * model.radius);
    c.far_z = s.far_z ? s.far_z : std::max(model.radius, z + 1.1f * model.radius);
    require(std::isfinite(c.far_z) && c.far_z > c.near_z && c.near_z > 0, "Invalid camera range in " + s.name);
    return c;
}

hg::ViewState FrameCamera::view(float aspect) const {
    auto state = hg::ComputePerspectiveViewState(hg::Mat4LookAtUp(eye, target, lens.up),
        fov * hg::Pi / 180.f, near_z, far_z, {aspect, 1.f});
    const auto &k = lens.intrinsics;
    if (k[0] > 0) {
        state.proj.m[0][0] = 2 * k[0];
        state.proj.m[1][1] = 2 * k[1];
        state.proj.m[0][2] = 2 * k[2] - 1;
        state.proj.m[1][2] = 1 - 2 * k[3];
    }
    if (lens.flip_x) state.proj.m[0][0] *= -1;
    return state;
}

} // namespace viewer
