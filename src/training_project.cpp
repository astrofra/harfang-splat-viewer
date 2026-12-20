#include "opensplat.h"
#include "training_files.h"

#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace viewer {

const char *layout_name(Layout layout) {
    switch (layout) {
    case Layout::nerfstudio: return "Nerfstudio";
    case Layout::colmap: return "COLMAP";
    case Layout::opensfm: return "OpenSfM";
    case Layout::openmvg: return "OpenMVG";
    default: return "Detect automatically";
    }
}

namespace {
using Json = nlohmann::json;
using Path = std::string;

void require(bool ok, const std::string &message) {
    if (!ok) throw std::runtime_error(message);
}

std::string clean_line(std::string text) {
    if (!text.empty() && text.back() == '\r') text.pop_back();
    return text;
}

template <class T> void put(std::ostream &out, const T &value) {
    out.write(reinterpret_cast<const char *>(&value), sizeof(T));
}

// COLMAP 3.x and 4.x share the same camera, image and point records. OpenSplat
// uses the intrinsics, poses and colored seeds. Tracks are skipped by the reader.
struct Records {
    std::ifstream input;
    std::istringstream row;
    std::ofstream output;
    bool binary;
    uint64_t count = 0, expected = 0, length = 0;
    Path file;

    Records(const Path &source, const Path &destination, bool bin)
        : input(native_name(source).c_str(), std::ios::binary), binary(bin), file(source) {
        length = hg::GetFileInfo(file.c_str()).size;
        row.imbue(std::locale::classic());
        if (binary) {
            expected = get<uint64_t>();
            require(expected <= length, "Invalid record count in " + file);
        }
        if (!destination.empty()) {
            output.open(native_name(destination).c_str(), std::ios::binary);
            require(output.good(), "Cannot write " + destination);
            put(output, count);
        }
    }

    bool next() {
        if (binary) {
            if (count == expected) return false;
        } else {
            std::string text;
            do {
                if (!std::getline(input, text)) {
                    require(input.eof(), "Cannot read " + file);
                    return false;
                }
            } while (text.empty() || text[0] == '#' || text[0] == '\r');
            row.clear();
            row.str(clean_line(text));
        }
        ++count;
        return true;
    }

    template<class T> T get() {
        T value{};
        if (binary) input.read(reinterpret_cast<char *>(&value), sizeof(value));
        else row >> value;
        if (!(binary ? bool(input) : bool(row)) || !std::isfinite(double(value)))
            throw std::runtime_error("Invalid COLMAP record in " + file);
        return value;
    }

    template<class T> T field() {
        auto value = get<T>();
        if (output.is_open()) put(output, value);
        return value;
    }

    void skip_tracks(bool image) {
        if (binary) {
            const uint64_t n = get<uint64_t>(), stride = image ? 24 : 8;
            const auto pos = uint64_t(input.tellg());
            require(pos <= length && n <= (length - pos) / stride, "Truncated COLMAP file " + file);
            input.seekg(std::streamoff(n * stride), std::ios::cur);
        } else if (image) {
            std::string observations;
            require(bool(std::getline(input, observations)), "Missing COLMAP observations in " + file);
        }
        if (output.is_open()) put(output, uint64_t(0));
    }

    void finish() {
        require(count > 0, "Empty COLMAP model file " + file);
        if (output.is_open()) {
            output.seekp(0);
            put(output, count);
            output.close();
            require(output.good(), "Cannot finish staging COLMAP. Check free disk space.");
        }
    }
};

struct Project {
    const TrainingRequest &r;
    ProjectInfo &info;
    const std::atomic<bool> &cancel;
    Path root, target;
    std::map<Path, Path> files;

    void check() const {
        if (cancel) throw std::runtime_error("Canceled.");
    }

    Path resolve(const Path &base, const Path &reference) const {
        check();
        require(!reference.empty() && reference.find('\0') == Path::npos, "Empty or invalid project path.");
        auto p = resolved_path(hg::IsPathAbsolute(reference) ? reference : base + "/" + reference);
        require(!p.empty(), "Missing or unreadable project input: " + reference);
        require(within_tree(root, p), "Reference outside the project: " + reference);
        return p;
    }

    Path source(const Path &base, const Path &ref) {
        const auto p = resolve(base, ref);
        const auto stat = hg::GetFileInfo(p.c_str());
        require(stat.is_file && stat.size && std::ifstream(native_name(p).c_str(), std::ios::binary).good(),
            "Empty or unreadable file: " + ref);
        info.input_bytes += stat.size;
        return p;
    }

    Path staged(const Path &name) const { return target.empty() ? "" : target + "/" + name; }

    void copy(const Path &src, const Path &relative) {
        if (target.empty()) return;
        const auto record = files.emplace(hg::tolower(relative), src);
        if (!record.second) {
            require(record.first->second == src, "Conflicting image or mask paths: " + relative);
            return;
        }
        const auto dest = staged(relative), dir = hg::GetFilePath(dest);
        if (!hg::IsDir(dir.c_str()) && !hg::MkTree(dir.c_str(), 0700)) throw std::runtime_error("Cannot create " + dir);
        copy_checked(src, dest, cancel, false);
    }

    void write(const Path &name, const std::string &data) {
        if (target.empty()) return;
        std::ofstream out(native_name(staged(name)).c_str(), std::ios::binary);
        out << data;
        out.close();
        require(out.good(), "Cannot stage " + name + ". Check available space.");
    }

    void mask(const Path &image, const Path &alias) {
        const auto name = hg::CutFilePath(image);
        for (const char *dir : {"masks", "mask", "segmentation", "dynamic_masks"}) {
            const auto base = root + "/" + dir;
            if (!hg::IsDir(base.c_str())) continue;
            for (const char *ext : {".png", ".jpg", ".jpeg", ".mask.png"}) {
                for (const auto &candidate : {hg::CutFileExtension(name) + ext, name + ext}) {
                    if (hg::IsFile((base + "/" + candidate).c_str())) {
                        copy(source(base, candidate), "masks/" + hg::GetFileName(alias) + ext);
                        return;
                    }
                }
            }
        }
    }

    Path image(const Path &base, const Path &ref, Path *original = nullptr) {
        const auto p = source(base, ref);
        if (original) *original = p;
        ++info.images;
        auto relative = p.substr(root.size() + (root.back() == '/' ? 0 : 1));
        if (relative.compare(0, 7, "images/") == 0) relative.erase(0, 7);
#ifdef _WIN32
        // Some OpenCV builds use the system code page when opening narrow paths.
        if (std::any_of(relative.begin(), relative.end(), [](unsigned char c) { return c >= 128; }))
            relative = "view_" + std::to_string(info.images) + "." + hg::GetFileExtension(p);
#endif
        copy(p, "images/" + relative);
        if (r.masks) mask(ref, relative);
        return relative;
    }

    void colmap() {
        Path dir;
        bool bin = false;
        for (bool binary : {true, false}) {
            for (const auto &base : {root, root + "/sparse/0", root + "/sparse"}) {
                if (hg::IsFile((base + "/cameras" + (binary ? ".bin" : ".txt")).c_str())) {
                    dir = base;
                    bin = binary;
                    break;
                }
            }
            if (!dir.empty()) break;
        }
        require(!dir.empty(), "Missing COLMAP cameras.bin or cameras.txt. Choose the root containing images/ and the model.");
        if (!bin) info.warning = "COLMAP text will be converted to binary in a temporary working copy. ";
        const auto ext = bin ? ".bin" : ".txt";
        Records cameras(source(dir, std::string("cameras") + ext), staged("cameras.bin"), bin);
        const std::map<int, std::pair<std::string, int>> models{{0, {"SIMPLE_PINHOLE", 3}}, {1, {"PINHOLE", 4}},
            {2, {"SIMPLE_RADIAL", 4}}, {4, {"OPENCV", 8}}, {6, {"FULL_OPENCV", 12}}};
        std::map<uint32_t, ColmapView> lenses;
        while (cameras.next()) {
            check();
            const auto id = cameras.field<uint32_t>();
            require(!lenses.count(id), "Duplicate COLMAP camera ID.");
            int model = -1;
            std::string name;
            if (bin) {
                model = cameras.get<int>();
                name = std::to_string(model);
            } else {
                cameras.row >> name;
                for (const auto &m : models) if (m.second.first == name) model = m.first;
            }
            require(models.count(model) != 0, "Unsupported COLMAP camera model: " + name);
            if (cameras.output.is_open()) put(cameras.output, model);
            const auto width = cameras.field<uint64_t>(), height = cameras.field<uint64_t>();
            require(width && height, "Invalid COLMAP image dimensions.");
            const int fy_index = model == 0 || model == 2 ? 0 : 1;
            auto &lens = lenses[id];
            lens.width = width;
            lens.height = height;
            for (int i = 0; i < models.at(model).second; ++i) {
                const double param = cameras.field<double>();
                if (i <= fy_index) require(param > 0, "Invalid COLMAP focal length.");
                if (i == 0) lens.fx = param;
                if (i == fy_index) lens.fy = param;
                if (i == fy_index + 1) lens.cx = param;
                if (i == fy_index + 2) lens.cy = param;
                if (i > fy_index + 2 && param != 0) lens.distorted = true;
            }
        }
        cameras.finish();
        Records images(source(dir, std::string("images") + ext), staged("images.bin"), bin);
        while (images.next()) {
            check();
            images.field<uint32_t>();
            std::array<double, 7> pose;
            for (auto &value : pose) value = images.field<double>();
            const auto camera = images.field<uint32_t>();
            require(lenses.count(camera) != 0, "COLMAP image refers to an unknown camera.");
            auto view = lenses.at(camera);
            view.pose = pose;
            if (images.count == 1) {
                info.first_pose = pose;
                info.first_fov = float(2. * std::atan(double(view.height) / (2. * view.fy)));
            }
            Path name;
            if (bin) {
                char c;
                while (images.input.get(c) && c && name.size() < 32768) name += c;
                require(images.input.good() && !c, "Invalid image path in images.bin.");
            } else std::getline(images.row >> std::ws, name);
            const auto alias = image(root + "/images", name, &view.image);
            if (r.collect_geometry && target.empty()) info.views.push_back(std::move(view));
            if (images.output.is_open()) images.output.write(alias.c_str(), alias.size() + 1);
            images.skip_tracks(true);
        }
        images.finish();
        if (r.validation_only && target.empty()) return; // A held-out camera need not have sparse observations.
        Records points(source(dir, std::string("points3D") + ext), staged("points3D.bin"), bin);
        while (points.next()) {
            check();
            points.field<uint64_t>();
            std::array<float, 3> point;
            for (int i = 0; i < 3; ++i) {
                const double value = points.field<double>();
                info.point_center[i] += value;
                point[i] = float(value);
            }
            if (r.collect_geometry && target.empty() && info.seeds.size() < 100000) info.seeds.push_back(point);
            for (int i = 0; i < 3; ++i) {
                const int c = bin ? points.get<uint8_t>() : points.get<int>();
                require(c >= 0 && c <= 255, "Invalid COLMAP point color.");
                if (points.output.is_open()) put(points.output, uint8_t(c));
            }
            points.field<double>();
            points.skip_tracks(false);
        }
        points.finish();
        info.points = points.count;
        for (double &v : info.point_center) v /= info.points;
    }

    Json json_file(const Path &base, const Path &name) {
        std::ifstream in(native_name(source(base, name)).c_str());
        return Json::parse(in);
    }

    void cloud(const Path &ref) {
        const auto src = source(root, ref);
        std::ifstream in(native_name(src).c_str(), std::ios::binary);
        std::string line;
        bool end = false, red = false, green = false, blue = false;
        while (std::getline(in, line) && in.tellg() <= std::streamoff(65536)) {
            line = clean_line(line);
            if (line == "end_header") { end = true; break; }
            if (line.compare(0, 15, "element vertex ") == 0) info.points = std::stoull(line.substr(15));
            red |= hg::ends_with(line, " red");
            green |= hg::ends_with(line, " green");
            blue |= hg::ends_with(line, " blue");
        }
        require(end && info.points && red && green && blue && in.peek() != EOF, "Expected a nonempty colored point cloud in " + ref);
        copy(src, "colorized.ply");
    }

    void nerfstudio() {
        auto data = json_file(root, "transforms.json");
        const auto model = data.value("camera_model", "");
        require(!model.empty(), "Missing camera_model in transforms.json.");
        require(model == "OPENCV" || model == "PINHOLE" || model == "SIMPLE_PINHOLE",
            "Unsupported Nerfstudio camera model: " + model);
        cloud(data.at("ply_file_path").get<Path>());
        for (auto &frame : data.at("frames")) {
            auto &pose = frame.at("transform_matrix");
            require(pose.size() == 4, "Expected a calibrated 4x4 transform_matrix.");
            for (const auto &row : pose) require(row.size() == 4, "Invalid transform_matrix row.");
            for (const auto &key : {"w", "h", "fl_x", "fl_y"})
                require(frame.value(key, data.value(key, 0.)) > 0, std::string("Missing camera calibration: ") + key);
            frame["file_path"] = "images/" + image(root, frame.at("file_path").get<Path>());
        }
        data["ply_file_path"] = "colorized.ply";
        if (!target.empty()) write("transforms.json", data.dump());
    }

    void opensfm() {
        const auto base = hg::IsFile((root + "/reconstruction.json").c_str()) ? root : root + "/opensfm";
        auto all = json_file(base, "reconstruction.json");
        require(all.is_array() && !all.empty(), "No OpenSfM reconstruction.");
        if (all.size() > 1) info.warning = "Only the first OpenSfM reconstruction will be used. ";
        auto &data = all.at(0);
        std::map<Path, Path> names;
        std::ifstream list(native_name(source(base, "image_list.txt")).c_str());
        std::string line, output;
        while (std::getline(list, line)) {
            check();
            line = clean_line(line);
            if (!line.empty()) names[hg::CutFilePath(line)] = line;
        }
        auto &shots = data.at("shots");
        Json updated = Json::object();
        for (auto it = shots.begin(); it != shots.end(); ++it) {
            const auto cam = it.value().at("camera").get<Path>();
            const auto model = data.at("cameras").at(cam).at("projection_type").get<Path>();
            require(model == "perspective" || model == "brown", "Unsupported OpenSfM camera: " + model);
            require(names.count(it.key()) > 0, "Missing shot in image_list.txt: " + it.key());
            const auto alias = image(base, names.at(it.key()));
            updated[hg::CutFilePath(alias)] = it.value();
            output += "images/" + alias + "\n";
        }
        info.points = data.at("points").size();
        if (!target.empty()) {
            shots = std::move(updated);
            all.erase(all.begin() + 1, all.end());
            write("reconstruction.json", all.dump());
            write("image_list.txt", output);
        }
    }

    void openmvg() {
        auto data = json_file(root, "sfm_data.json");
        const auto base = resolve(root, data.at("root_path").get<Path>());
        cloud("colorized.ply");
        require(!data.at("extrinsics").empty() && !data.at("intrinsics").empty(), "Missing OpenMVG poses or cameras.");
        for (const auto &entry : data["intrinsics"]) {
            auto model = entry.at("value").value("polymorphic_name", "pinhole");
            require(model == "pinhole" || model == "pinhole_brown_t2", "Unsupported OpenMVG camera: " + model);
        }
        for (auto &view : data.at("views")) {
            auto &v = view.at("value").at("ptr_wrapper").at("data");
            const auto sub = v.value("local_path", "");
            v["filename"] = image(sub.empty() ? base : resolve(base, sub), v.at("filename").get<Path>());
            v["local_path"] = "";
        }
        data["root_path"] = "project/images";
        if (!target.empty()) write("sfm_data.json", data.dump());
    }

    void process() {
        require(!root.empty() && hg::IsDir(root.c_str()), "Select a reconstruction folder.");
        auto has = [&](const char *name) { return hg::Exists((root + "/" + name).c_str()); };
        auto &layouts = info.layouts;
        if (has("transforms.json")) layouts.push_back(Layout::nerfstudio);
        if (has("sparse") || has("cameras.bin") || has("cameras.txt")) layouts.push_back(Layout::colmap);
        if (has("reconstruction.json") || has("opensfm/reconstruction.json")) layouts.push_back(Layout::opensfm);
        if (has("sfm_data.json")) layouts.push_back(Layout::openmvg);
        require(!layouts.empty(), "Images alone need reconstruction first. Choose COLMAP, Nerfstudio, OpenSfM or OpenMVG.");
        info.selected = r.layout == Layout::automatic ? layouts.front() : r.layout;
        require(std::find(layouts.begin(), layouts.end(), info.selected) != layouts.end(), "Selected layout is missing.");
        switch (info.selected) {
        case Layout::nerfstudio: nerfstudio(); break;
        case Layout::colmap: colmap(); break;
        case Layout::opensfm: opensfm(); break;
        case Layout::openmvg: openmvg(); break;
        default: throw std::runtime_error("Choose a project layout.");
        }
        require(info.images && (info.points || (r.validation_only && target.empty())),
            "Training needs both calibrated images and nonempty sparse points.");
        if (r.budget > 0 && info.points > uint64_t(r.budget)) info.warning += "Initial points exceed the Gaussian budget. ";
        training_args(r);
        const uint64_t bands = r.degree * (r.degree + 2);
        info.output_bytes = 65536 + r.budget * (68 + 12 * bands);
        info.preview_bytes = 65536 + r.budget * (64 + 16 * bands);
    }
};
} // namespace

ProjectInfo inspect_project(const TrainingRequest &r, const std::atomic<bool> &cancel) {
    ProjectInfo info;
    try {
        Project{r, info, cancel, resolved_path(r.project), {}, {}}.process();
        if (!r.destination.empty()) {
            check_destination(r.project, r.destination);
            check_space(r, info);
        }
    } catch (const std::exception &e) {
        info.error = e.what();
    }
    return info;
}

void stage_project(const TrainingRequest &r, const std::string &target, const std::atomic<bool> &cancel) {
    ProjectInfo info;
    require(hg::MkDir(target.c_str(), 0700), "Cannot create the temporary working folder.");
    Project{r, info, cancel, resolved_path(r.project), target, {}}.process();
}

} // namespace viewer
