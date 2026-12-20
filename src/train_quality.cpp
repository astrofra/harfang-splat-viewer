#include "train_job.h"
#include "render_job.h"
#include "splat_io.h"
#include "work_directory.h"

#include <engine/picture.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/quaternion.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace viewer {
namespace generation {
namespace {
using hg::Vec3;
using Path = std::string;

void ensure(bool ok, const Path &why) {
    if (!ok) throw std::runtime_error(why);
}

template<class T> Vec3 xyz(const std::array<T, 3> &p) { return {float(p[0]), float(p[1]), float(p[2])}; }
Json vector(const Vec3 &v) { return {v.x, v.y, v.z}; }

struct Camera {
    Vec3 eye, right, down, forward;

    explicit Camera(const ColmapView &v) {
        const auto &p = v.pose;
        hg::Quaternion q(float(-p[1]), float(-p[2]), float(-p[3]), float(p[0]));
        ensure(std::abs(hg::Len(q) - 1) < .001f, "Invalid COLMAP rotation: " + v.image);
        q = hg::Normalize(q);
        eye = hg::Rotate(q, Vec3(float(-p[4]), float(-p[5]), float(-p[6])));
        right = hg::Rotate(q, Vec3(1, 0, 0));
        down = hg::Rotate(q, Vec3(0, 1, 0));
        forward = hg::Rotate(q, Vec3(0, 0, 1));
    }

    bool project(const ColmapView &v, const Vec3 &point, int &x, int &y) const {
        const auto d = point - eye;
        const double z = hg::Dot(d, forward);
        if (!(z > 0)) return false;
        const double u = v.cx + v.fx * hg::Dot(d, right) / z, w = v.cy + v.fy * hg::Dot(d, down) / z;
        if (!(u >= 0 && u < v.width && w >= 0 && w < v.height)) return false;
        x = int(u);
        y = int(w);
        return true;
    }
};

hg::Picture load(const ColmapView &v) {
    hg::Picture image;
    ensure(hg::LoadPicture(image, v.image.c_str()) && image.GetWidth() == v.width && image.GetHeight() == v.height,
        "Cannot decode image at its calibrated size: " + v.image);
    return image;
}

void save(const hg::Picture &image, const Path &path) {
    ensure(hg::SavePNG(image, path.c_str()), "Cannot save " + path);
}

// Compare 8-bit RGB after rendering. SSIM uses population moments on disjoint
// 8x8 windows, averaged over channels, with partial blocks at the boundaries.
Json compare(const hg::Picture &truth, const hg::Picture &render, const Path &path) {
    const int w = truth.GetWidth(), h = truth.GetHeight();
    ensure(render.GetWidth() == w && render.GetHeight() == h, "Mismatched quality image sizes.");
    hg::Picture comparison(uint16_t(3 * w), uint16_t(h), hg::PF_RGBA32);
    double squared = 0, absolute = 0, ssim = 0;
    int windows = 0;
    for (int by = 0; by < h; by += 8)
        for (int bx = 0; bx < w; bx += 8)
            for (int c = 0; c < 3; ++c) {
                double n = 0, a = 0, b = 0, aa = 0, bb = 0, ab = 0;
                for (int y = by; y < std::min(h, by + 8); ++y)
                    for (int x = bx; x < std::min(w, bx + 8); ++x) {
                        const int i = 4 * (y * w + x) + c;
                        const int p = truth.GetData()[i], q = render.GetData()[i], d = std::abs(p - q);
                        auto out = comparison.GetData() + 4 * (y * 3 * w + x);
                        out[c] = uint8_t(p);
                        out[4 * w + c] = uint8_t(q);
                        out[8 * w + c] = uint8_t(std::min(255, d * 4));
                        out[3] = out[4 * w + 3] = out[8 * w + 3] = 255;
                        squared += d * d;
                        absolute += d;
                        ++n;
                        a += p; b += q; aa += p * p; bb += q * q; ab += p * q;
                    }
                a /= n;
                b /= n;
                const double c1 = 6.5025, c2 = 58.5225;
                ssim += ((2 * a * b + c1) * (2 * (ab / n - a * b) + c2)) /
                    ((a * a + b * b + c1) * (aa / n - a * a + bb / n - b * b + c2));
                ++windows;
            }
    save(comparison, path);
    const double samples = 3. * w * h, mse = squared / samples;
    return {{"psnr_db", mse ? 10 * std::log10(65025. / mse) : 120.}, {"ssim", ssim / windows},
        {"mae_8bit", absolute / samples}, {"comparison", path}};
}

void write_model(const hg::GaussianSplatData &data, const Path &path, const std::atomic<bool> &cancel) {
    WorkDirectory stage(hg::GetFilePath(path));
    const auto temp = stage.file("model.ply");
    write_ply(data, temp, cancel);
    ensure(!cancel && read_splats(temp).count == data.count && publish(temp, path), "Cannot verify or save " + path);
}
void check_cameras(const ProjectInfo &info) {
    ensure(!info.views.empty(), "Calibrated views require a COLMAP project.");
    for (const auto &v : info.views) {
        ensure(!v.distorted, "Undistort the COLMAP reconstruction before using calibrated QA or a background.");
        ensure(v.width <= 65535 && v.height <= 65535 && v.width * v.height <= 268435456, "Image too large: " + v.image);
        Camera camera(v);
    }
}
} // namespace

void check_quality(Quality &quality, const ProjectInfo &info) {
    check_cameras(info);
    const auto &first = info.views.front();
    if (!quality.width) quality.width = int(first.width);
    const auto height = std::round(double(quality.width) * first.height / first.width);
    ensure(quality.width >= 16 && height >= 16 && quality.width <= 8192 && height <= 8192,
        "Select a quality width yielding a 16..8192 pixel frame.");
    quality.height = int(height);
    for (const auto &v : info.views)
        ensure(v.width * first.height == v.height * first.width, "Use a common aspect ratio for quality views.");
}

Json measure(const Quality &quality, const ProjectInfo &reference, const Path &input, const Path &output,
        const Path &assets, const std::atomic<bool> &cancel) {
    const size_t count = std::min(reference.views.size(), size_t(quality.views));
    const int w = quality.width, h = quality.height;
    const auto renders = output + "/renders";
    Json job = {{"input", input}, {"output_dir", renders}, {"width", w}, {"height", h}, {"shots", Json::array()}};
    std::vector<const ColmapView *> selected;
    for (size_t i = 0; i < count; ++i) {
        const auto &v = reference.views[i * reference.views.size() / count];
        const Camera camera(v);
        Json pose = {{"eye", vector(camera.eye)}, {"target", vector(camera.eye + camera.forward)},
            {"up", vector(camera.down * -1.f)}, {"flip_x", true},
            {"intrinsics", {v.fx / v.width, v.fy / v.height, v.cx / v.width, v.cy / v.height}}};
        job["shots"].push_back({{"name", "view_" + std::to_string(i)}, {"camera", pose}});
        selected.push_back(&v);
    }
    const auto replay = output + "/render.json";
    ensure(hg::StringToFile(replay.c_str(), job.dump(2).c_str()), "Cannot write render job.");
    render_batch(parse_job(job.dump(), output), assets, cancel);
    const auto manifest = Json::parse(hg::FileToString((renders + "/manifest.json").c_str(), true));
    double sum_psnr = 0, sum_ssim = 0, worst = 1e9;
    int blank = 0;
    Json frames = Json::array();
    size_t worst_view = 0;
    for (size_t i = 0; i < count; ++i) {
        ensure(!cancel, "Canceled.");
        const auto &v = *selected[i];
        const auto &item = manifest.at("outputs").at(i);
        const auto path = item.at("path").get<Path>();
        auto truth = load(v);
        if (w != truth.GetWidth() || h != truth.GetHeight()) truth = hg::Resize(truth, uint16_t(w), uint16_t(h));
        hg::Picture render;
        ensure(hg::LoadPNG(render, path.c_str()), "Cannot read rendered view " + path);
        auto result = compare(truth, render, output + "/compare_" + std::to_string(i) + ".png");
        result["reference"] = v.image;
        result["render"] = path;
        result["blank"] = item.at("blank_frames").get<int>() > 0;
        blank += int(result["blank"].get<bool>());
        const double psnr = result["psnr_db"].get<double>();
        if (psnr < worst) { worst = psnr; worst_view = i; }
        sum_psnr += psnr;
        sum_ssim += result["ssim"].get<double>();
        frames.push_back(std::move(result));
    }
    const double psnr = sum_psnr / count, ssim = sum_ssim / count;
    return {{"split", quality.split}, {"views", count}, {"mean_psnr_db", psnr}, {"mean_ssim", ssim},
        {"width", w}, {"height", h}, {"thresholds", {{"min_psnr_db", quality.min_psnr},
            {"min_ssim", quality.min_ssim}, {"max_blank_views", quality.max_blank}}},
        {"worst_view", worst_view}, {"worst_psnr_db", worst}, {"blank_views", blank},
        {"passed", psnr >= quality.min_psnr && ssim >= quality.min_ssim && blank <= quality.max_blank},
        {"render_job", replay}, {"render_manifest", renders + "/manifest.json"}, {"frames", std::move(frames)}};
}

float minimum_radius(const ProjectInfo &info, const std::array<double, 3> &center) {
    float minimum = 0;
    for (const auto &v : info.views) minimum = std::max(minimum, hg::Len(Camera(v).eye - xyz(center)));
    for (const auto &p : info.seeds) minimum = std::max(minimum, hg::Len(xyz(p) - xyz(center)));
    return minimum;
}

void check_radius(Background &bg, const ProjectInfo &info, const ProjectInfo &validation) {
    check_cameras(info);
    if (!bg.custom_center) bg.center = info.point_center;
    const auto minimum = std::max(minimum_radius(info, bg.center), minimum_radius(validation, bg.center));
    ensure(bg.radius > minimum, "Background radius must enclose cameras and sparse samples. Increase it above " +
        std::to_string(minimum) + " project units.");
}

Json materialize(const Background &bg, const ProjectInfo &info, const Path &input, const Path &output,
        const std::atomic<bool> &cancel) {
    const Vec3 center = xyz(bg.center);
    const float radius = float(bg.radius);
    auto model = read_splats(input);
    const uint32_t count = uint32_t(bg.count);
    ensure(model.count + count <= import_limit(std::max(1u, model.sh_degree)), "Background would exceed the viewer import budget.");
    std::vector<Vec3> normals;
    for (uint32_t i = 0; i < count; ++i) {
        const double z = 1 - 2 * (i + .5) / count, r = std::sqrt(1 - z * z), a = i * 2.399963229728653;
        normals.emplace_back(float(r * std::cos(a)), float(r * std::sin(a)), float(z));
    }
    // Project scene seeds as an occlusion mask. A channel median across cameras
    // suppresses transient foreground that slips between the sparse samples.
    using Color = std::array<uint8_t, 3>;
    std::vector<std::vector<Color>> observations(count);
    const size_t views = std::min(info.views.size(), size_t(bg.views));
    for (size_t i = 0; i < views; ++i) {
        ensure(!cancel, "Canceled.");
        const auto &v = info.views[i * info.views.size() / views];
        const Camera camera(v);
        const auto image = load(v);
        constexpr int grid = 128;
        std::array<bool, grid * grid> mask{};
        int x, y;
        for (const auto &p : info.seeds) {
            if (!camera.project(v, xyz(p), x, y)) continue;
            const int u = int(x * grid / v.width), w = int(y * grid / v.height);
            for (int row = std::max(0, w - 2); row <= std::min(grid - 1, w + 2); ++row)
                for (int col = std::max(0, u - 2); col <= std::min(grid - 1, u + 2); ++col)
                    mask[row * grid + col] = true;
        }
        for (uint32_t k = 0; k < count; ++k) {
            if (!camera.project(v, center + radius * normals[k], x, y) || mask[y * grid / v.height * grid + x * grid / v.width]) continue;
            const auto rgb = image.GetData() + 4 * (y * v.width + x);
            observations[k].push_back({{rgb[0], rgb[1], rgb[2]}});
        }
    }

    // Fill unseen directions with a smooth estimate from nearby observed sectors.
    // The coverage figure always excludes these extrapolated samples.
    struct Sector { Vec3 axis{0,0,0}, sum{0,0,0}; int n = 0; };
    std::array<Sector, 512> sectors{};
    std::vector<Vec3> colors(count);
    uint32_t measured = 0;
    for (uint32_t i = 0; i < count; ++i) {
        auto &samples = observations[i];
        if (samples.empty()) continue;
        ++measured;
        for (int c = 0; c < 3; ++c) {
            auto mid = samples.begin() + samples.size() / 2;
            std::nth_element(samples.begin(), mid, samples.end(), [c](const Color &a, const Color &b) { return a[c] < b[c]; });
            colors[i][c] = (*mid)[c] / 255.f;
        }
        const Vec3 n = normals[i];
        const int row = std::min(15, int((n.z + 1) * 8));
        const int col = std::min(31, int((std::atan2(n.y, n.x) + hg::Pi) * (16.f / hg::Pi)));
        auto &sector = sectors[row * 32 + col];
        sector.sum += colors[i];
        sector.axis += n;
        ++sector.n;
    }
    ensure(measured > 0, "No unoccluded background samples found.");
    for (auto &s : sectors) if (s.n) { s.axis = hg::Normalize(s.axis); s.sum /= float(s.n); }

    hg::GaussianSplatData shell;
    shell.count = shell.source_count = count;
    shell.base.resize(size_t(count) * 16);
    const float sigma = .82f * radius * std::sqrt(4.f * hg::Pi / count);
    for (uint32_t i = 0; i < count; ++i) {
        if (!(i % 512)) ensure(!cancel, "Canceled.");
        auto n = normals[i];
        if (observations[i].empty()) {
            float weight = 0;
            Vec3 sum{0, 0, 0};
            for (const auto &s : sectors) if (s.n) {
                const float w = std::exp(38.f * (hg::Dot(n, s.axis) - 1.f));
                sum += s.sum * w;
                weight += w;
            }
            colors[i] = sum / weight;
        }
        // Rotate local +Z onto the radial normal. The two broad axes are tangent.
        const auto q = hg::Normalize(hg::Quaternion(-n.y, n.x, 0, 1 + n.z));
        const auto p = center + radius * n;
        float *b = shell.base.data() + size_t(i) * 16;
        b[0] = p.x; b[1] = p.y; b[2] = p.z; b[3] = bg.opacity;
        b[4] = b[5] = sigma; b[6] = .025f * sigma;
        b[8] = q.w; b[9] = q.x; b[10] = q.y; b[11] = q.z;
        for (int c = 0; c < 3; ++c) b[12 + c] = (colors[i][c] - .5f) / .28209479177f;
    }
    write_model(shell, output + "/background.ply", cancel);
    model.base.insert(model.base.end(), shell.base.begin(), shell.base.end());
    model.count += count;
    model.higher_sh.resize(size_t(model.count) * 4 * model.sh_degree * (model.sh_degree + 2), 0);
    write_model(model, output + "/composite.ply", cancel);
    return {{"radius", radius}, {"center", bg.center}, {"count", count}, {"views", views}, {"measured", measured},
        {"coverage", double(measured) / count}, {"extrapolated", count - measured}, {"tangent_sigma", sigma},
        {"layer", output + "/background.ply"}, {"composite", output + "/composite.ply"}};
}

} // namespace generation
} // namespace viewer
