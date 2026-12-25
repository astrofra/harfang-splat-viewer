#include "train_job.h"
#include "document.h"
#include "splat_io.h"
#include "trainer_process.h"
#include "training_files.h"
#include "work_directory.h"

#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/log.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace viewer {
namespace {
using namespace generation;
using Path = std::string;
using Clock = std::chrono::steady_clock;
volatile std::sig_atomic_t interrupted = 0;
void interrupt(int) { interrupted = 1; }

void require(bool ok, const std::string &message) {
    if (!ok) throw std::invalid_argument(message);
}

void fields(const Json &object, std::initializer_list<std::string> keys) {
    require(object.is_object(), "Expected an object.");
    for (auto it = object.begin(); it != object.end(); ++it)
        require(std::find(keys.begin(), keys.end(), it.key()) != keys.end(), "Unknown field: " + it.key());
}

int integer(const Json &o, const std::string &k, int fallback, int low, int high) {
    if (!o.contains(k)) return fallback;
    const auto &v = o.at(k);
    require(v.is_number_integer() && v >= low && v <= high,
        k + " must be an integer in " + std::to_string(low) + ".." + std::to_string(high));
    return v.get<int>();
}

double number(const Json &o, const std::string &k, double fallback, double low, double high) {
    if (!o.contains(k)) return fallback;
    const auto &v = o.at(k);
    require(v.is_number() && v >= low && v <= high, "Invalid " + k);
    return v.get<double>();
}

bool flag(const Json &o, const std::string &k, bool fallback) {
    if (!o.contains(k)) return fallback;
    require(o.at(k).is_boolean(), k + " must be boolean.");
    return o.at(k).get<bool>();
}

std::string text(const Json &o, const std::string &k, const std::string &fallback = {}) {
    if (!o.contains(k) && !fallback.empty()) return fallback;
    require(o.contains(k) && o.at(k).is_string(), "Expected string: " + k);
    const auto s = o.at(k).get<std::string>();
    require(!s.empty() && s.find('\0') == Path::npos, "Empty or invalid " + k);
    return s;
}

std::string choice(const Json &o, const std::string &k, std::initializer_list<std::string> values) {
    auto s = text(o, k, *values.begin());
    require(std::find(values.begin(), values.end(), s) != values.end(), "Invalid " + k + ": " + s);
    return s;
}

std::string dump(const Json &data, int indent = -1) {
    return data.dump(indent, ' ', false, Json::error_handler_t::replace);
}

void save(const Path &path, const std::string &data) {
    std::ofstream out(native_name(path).c_str(), std::ios::binary);
    out.write(data.data(), data.size());
    out.close();
    if (!out) throw std::runtime_error("Cannot write " + path);
}

Path resources() {
#ifdef __APPLE__
    return hg::PathJoin(application_directory(), "../Resources/training");
#else
    return hg::PathJoin(application_directory(), "training");
#endif
}

Path interpreter() {
#ifdef _WIN32
    const auto env = [](const char *key) {
        const auto value = _wgetenv(hg::utf8_to_wchar(key).c_str());
        return value ? hg::wchar_to_utf8(value) : Path();
    };
    const char delimiter = ';';
    const char *name = "python.exe";
    const auto local = hg::PathJoin(application_directory(), "tools/sfm-env/Scripts/python.exe");
#else
    const auto env = [](const char *key) { auto value = std::getenv(key); return value ? Path(value) : Path(); };
    const char delimiter = ':';
    const char *name = "python3";
    const auto local = hg::PathJoin(application_directory(), "../Helpers/sfm-env/bin/python3");
#endif
    const auto override_path = env("VIEWER_PYTHON");
    if (!override_path.empty()) {
        require(hg::IsPathAbsolute(override_path) && hg::IsFile(override_path.c_str()), "Invalid absolute VIEWER_PYTHON path.");
        return override_path;
    }
    if (hg::IsFile(local.c_str())) return local;
    std::istringstream paths(env("PATH"));
    Path dir;
    while (std::getline(paths, dir, delimiter)) {
        const auto file = hg::PathJoin(dir, name);
        if (hg::IsPathAbsolute(dir) && hg::IsFile(file.c_str())) return file;
    }
    throw std::runtime_error("Raw images need Python with pycolmap. Set VIEWER_PYTHON to the interpreter.");
}

struct Options {
    TrainingRequest request;
    Background bg;
    Quality quality;
    Json sfm;
    Path output, images, model;
    std::string mode, device;
    bool qa = false, sphere = false, hgs = false, optimize = false;
    Recipe recipe;
    int seconds = 0;
    bool accepts(const std::string &backend) const {
        const auto actual = hg::tolower(backend);
        return device == "auto" || device == actual || (device == "gpu" && (actual == "cuda" || actual == "mps"));
    }

    explicit Options(const Json &o, const Path &base) {
        fields(o, {"version", "mode", "output_dir", "project", "images", "model", "layout", "sfm", "training",
            "background", "quality", "optimization", "export_hgs", "timeout_seconds"});
        integer(o, "version", 1, 1, 1);
        mode = choice(o, "mode", {"train","inspect","prepare","evaluate"});
        auto absolute = [&](const std::string &key) {
            const auto path = text(o, key);
            return hg::IsPathAbsolute(path) ? hg::CleanPath(path) : hg::PathJoin(base, path);
        };
        require(o.contains("project") != o.contains("images"), "Specify either project or images.");
        require(o.contains("model") == (mode == "evaluate"), "Only evaluate requires a model.");
        require(!o.contains("training") || mode == "train", "training is only valid in train mode.");
        require(mode != "prepare" || o.contains("images"), "prepare needs an images directory.");
        require(mode == "train" || mode == "prepare" || !o.contains("images"), "inspect and evaluate need a prepared project.");
        require(o.contains("images") || !o.contains("sfm"), "sfm needs images.");
        require(o.contains("project") || !o.contains("layout"), "layout is only valid with project.");
        require((mode == "inspect") == !o.contains("output_dir"), "Use a new output_dir for all modes except inspect.");
        if (mode != "inspect") output = absolute("output_dir");
        if (mode == "evaluate") model = absolute("model");
        seconds = integer(o, "timeout_seconds", 0, 0, 604800);
        if (o.contains("project")) {
            request.project = absolute("project");
            const auto type = choice(o, "layout", {"auto","colmap","nerfstudio","opensfm","openmvg"});
            for (auto layout : {Layout::colmap, Layout::nerfstudio, Layout::opensfm, Layout::openmvg})
                if (hg::tolower(layout_name(layout)) == type) request.layout = layout;
        } else {
            images = absolute("images");
            sfm = o.value("sfm", Json::object());
            fields(sfm, {"matching", "stride", "threads", "max_image_size", "overlap", "shared_camera",
                "intrinsics", "min_registered_fraction", "validation_stride"});
            sfm["matching"] = choice(sfm, "matching", {"sequential","exhaustive"});
            sfm["stride"] = integer(sfm, "stride", 1, 1, 100000);
            if (sfm.contains("validation_stride")) integer(sfm, "validation_stride", 0, 2, 100000);
            sfm["threads"] = integer(sfm, "threads", 6, 1, 128);
            sfm["max_image_size"] = integer(sfm, "max_image_size", 2048, 128, 16384);
            sfm["overlap"] = integer(sfm, "overlap", 10, 1, 100);
            sfm["shared_camera"] = flag(sfm, "shared_camera", true);
            sfm["min_registered_fraction"] = number(sfm, "min_registered_fraction", .5, 0, 1);
            if (sfm.contains("intrinsics")) {
                const auto &k = sfm.at("intrinsics");
                require(k.is_array() && k.size() == 4 && std::all_of(k.begin(), k.end(), [](const Json &n) {
                    return n.is_number() && n >= 0 && n <= 1e7;
                }) && k[0] > 0 && k[1] > 0, "Expected intrinsics [fx, fy, cx, cy] in pixels.");
            }
        }
        const auto t = o.value("training", Json::object());
        fields(t, {"preset","iterations","downscale","sh_degree","max_gaussians","device","center","use_masks"});
        const bool quick = choice(t, "preset", {"full","quick"}) == "quick";
        request.iterations = integer(t, "iterations", quick ? 2000 : 30000, 1, 10000000);
        request.downscale = integer(t, "downscale", quick ? 2 : 1, 1, 4);
        require(request.downscale != 3, "downscale must be 1, 2 or 4.");
        request.degree = integer(t, "sh_degree", quick ? 1 : 3, 1, 3);
        request.budget = integer(t, "max_gaussians", quick ? 250000 : 1000000, 1, int(import_limit(request.degree)));
        device = choice(t, "device", {"auto","gpu","cuda","mps","cpu"});
        request.cpu = device == "cpu";
        request.center = flag(t, "center", false);
        request.masks = flag(t, "use_masks", true);
        sphere = o.contains("background");
        qa = o.contains("quality");
        optimize = o.contains("optimization");
        hgs = flag(o, "export_hgs", false);
        require(mode == "train" || mode == "evaluate" || (!sphere && !qa && !optimize && !o.contains("export_hgs")),
            "Post-processing requires train or evaluate mode.");
        require(!request.center || (!qa && !sphere), "Keep project coordinates for quality checks and spherical backgrounds.");
        if (sphere) {
            const auto &b = o.at("background");
            fields(b, {"radius", "center", "count", "views", "opacity"});
            require(b.contains("radius"), "A background requires radius in project units.");
            bg.radius = number(b, "radius", 0, .00001, 1e8);
            bg.count = integer(b, "count", bg.count, 128, 262144);
            bg.views = integer(b, "views", bg.views, 1, 512);
            bg.opacity = float(number(b, "opacity", bg.opacity, .001, .99999));
            bg.custom_center = b.contains("center");
            if (bg.custom_center) {
                const auto &p = b.at("center");
                require(p.is_array() && p.size() == 3, "Expected center [x,y,z].");
                for (int i = 0; i < 3; ++i) {
                    require(p[i].is_number() && std::abs(p[i].get<double>()) <= 1e8, "Invalid sphere center.");
                    bg.center[i] = p[i].get<double>();
                }
            }
        }
        if (qa) {
            const auto &q = o.at("quality");
            fields(q, {"split","views","width","min_psnr_db","min_ssim","max_blank_views"});
            quality.split = choice(q, "split", {"auto","validation","training"});
            quality.views = integer(q, "views", 30, 1, 128);
            quality.width = integer(q, "width", 0, 16, 8192);
            quality.min_psnr = number(q, "min_psnr_db", 0, 0, 120);
            quality.min_ssim = number(q, "min_ssim", -1, -1, 1);
            quality.max_blank = integer(q, "max_blank_views", 0, 0, 128);
        }
        if (optimize) {
            const auto &r = o.at("optimization");
            fields(r, {"method","max_splats","sh_degree","quantized"});
            recipe.uniform = choice(r, "method", {"merge","uniform"}) == "uniform";
            recipe.max_splats = integer(r, "max_splats", 0, 1, 2097152);
            recipe.degree = integer(r, "sh_degree", -1, 0, 3);
            recipe.quantized = flag(r, "quantized", true);
            require(mode != "train" || recipe.degree <= request.degree, "Cannot increase SH degree during optimization.");
        }
    }
};

struct TrainingJob {
    Clock::time_point start = Clock::now();
    Path output, stage = "parse";
    Json report = {{"version", 1}, {"ok", false}};
    std::atomic<bool> cancel{false}, finished{false};
    std::thread monitor;
    std::ofstream events;

    ~TrainingJob() { stop(); }

    void stop() {
        finished = true;
        if (monitor.joinable()) monitor.join();
    }

    double elapsed() const { return std::chrono::duration<double>(Clock::now() - start).count(); }

    void check() const {
        if (cancel || interrupted) throw std::runtime_error("Canceled.");
    }

    void progress(const Path &phase, Json status = Json::object()) {
        stage = phase;
        status["phase"] = phase;
        status["elapsed_seconds"] = elapsed();
        const auto line = dump(status);
        std::cerr << line << std::endl;
        if (events.is_open()) events << line << std::endl;
    }

    void begin(const Options &options, const Json &spec) {
        const auto root = resolved_path(options.images.empty() ? options.request.project : options.images);
        require(!root.empty() && hg::IsDir(root.c_str()), "Input directory not found.");
        if (!options.output.empty()) {
            const auto parent = resolved_path(hg::GetFilePath(options.output));
            require(!parent.empty() && hg::IsDir(parent.c_str()), "Output parent must exist.");
            require(!within_tree(root, parent), "Keep output_dir outside the input directory.");
            const auto directory = hg::tolower(parent + "/");
            require(directory.find("/assets_compiled/") == Path::npos && directory.find(".app/") == Path::npos,
                "Keep output_dir outside application bundles and compiled assets.");
            if (hg::Exists(options.output.c_str()) || !hg::MkDir(options.output.c_str(), 0700))
                throw std::runtime_error("Cannot create new output directory: " + options.output);
            output = resolved_path(options.output);
            if (output.empty()) throw std::runtime_error("Cannot resolve output directory.");
            report["output_dir"] = output;
            report["manifest"] = output + "/manifest.json";
            report["events"] = output + "/events.jsonl";
            auto replay = spec;
            replay[options.images.empty() ? "project" : "images"] = root;
            if (!options.model.empty()) replay["model"] = options.model;
            replay["output_dir"] = output;
            save(output + "/job.json", dump(replay, 2));
            events.open(native_name(output + "/events.jsonl").c_str(), std::ios::binary);
            if (!events) throw std::runtime_error("Cannot open event log.");
        }
        const int timeout = options.seconds;
        monitor = std::thread([this, timeout] {
            while (!finished) {
                if (interrupted || (timeout && elapsed() >= timeout) || (!output.empty() && hg::Exists((output + "/cancel").c_str()))) {
                    cancel = true;
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        });
    }

    void prepare(Options &options) {
        progress("reconstruction");
        WorkDirectory work(output);
        copy_checked(hg::PathJoin(resources(), "sfm.py"), work.file("sfm.py"), cancel, true);
        save(work.file("request.json"), dump({{"images", options.images}, {"sfm", options.sfm}, {"cpu", options.request.cpu}}));
        report["sfm_log"] = output + "/sfm.log";
        std::ofstream log(native_name(output + "/sfm.log").c_str(), std::ios::binary);
        std::string tail;
        const auto code = trainer_process(interpreter(), {"-I", "-u", "sfm.py"}, work.path, cancel, 0,
            [&](const char *bytes, size_t n) {
                log.write(bytes, n);
                tail.append(bytes, n);
                if (tail.size() > 900) tail.erase(0, tail.size() - 900);
            });
        if (hg::IsFile(work.file("sfm.json").c_str()))
            report["sfm"] = Json::parse(hg::FileToString(work.file("sfm.json").c_str(), true));
        if (code) throw std::runtime_error("Image reconstruction failed. " + tail);
        options.request.project = output + "/project";
        if (!publish(work.file("project"), options.request.project))
            throw std::runtime_error("Could not save the reconstructed project.");
        report["project"] = options.request.project;
    }

    void wait(Document &doc, const Path &phase, const Options *options = nullptr) {
        Path previous;
        double last = -1;
        while (doc.busy()) {
            if (cancel) doc.cancel();
            const Path step(doc.stage());
            if (step != previous || elapsed() - last >= 1.) {
                Json info = {{"stage", step}};
                if (doc.training()) {
                    auto s = doc.training_status();
                    if (options && !s.backend.empty() && !options->accepts(s.backend)) doc.cancel();
                    info["backend"] = s.backend;
                    info["iteration"] = s.step;
                    info["iterations"] = s.iterations;
                    if (s.step) info["loss"] = s.loss;
                    if (s.image_total) info["images"] = {s.images, s.image_total};
                }
                progress(phase, info);
                last = elapsed();
                previous = step;
            }
            doc.poll(1.5f);
            if (doc.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(75));
        }
        check();
        if (!doc.error.empty()) {
            if (!doc.recovery_file().empty() && publish(doc.recovery_file(), output + "/recovery.ply")) {
                report["recovery_file"] = output + "/recovery.ply";
                report["unverified"] = doc.unverified;
            }
            throw std::runtime_error(doc.error);
        }
        if (!doc.original) throw std::runtime_error("No capture was produced.");
    }

    int run(Options &options, const Json &spec, const Path &assets, const Path &reducer) {
        auto &r = options.request;
        report["mode"] = options.mode;
        begin(options, spec);
        if (!options.images.empty()) {
            prepare(options);
            if (report.at("sfm").at("registered_fraction") < options.sfm.at("min_registered_fraction")) {
                report["error"] = "Too few images registered. Check overlap and calibration.";
                return 3;
            }
        }
        progress("inspection");
        r.collect_geometry = options.sphere || options.qa || options.mode == "inspect" || options.mode == "prepare";
        const auto info = inspect_project(r, cancel);
        if (!info.error.empty()) throw std::runtime_error(info.error);
        report["project"] = resolved_path(r.project);
        report["dataset"] = {{"layout", layout_name(info.selected)}, {"images", info.images}, {"points", info.points},
            {"point_center", info.point_center}, {"input_bytes", info.input_bytes}, {"warning", info.warning}};
        if (info.selected == Layout::colmap && r.collect_geometry)
            report["dataset"]["minimum_background_radius"] = minimum_radius(info, info.point_center);
        if (options.mode == "prepare") return 0;
        if (options.mode == "inspect") {
            report["ply_coordinate_system"] = "RDF";
            const auto trainer = probe_trainer(r, cancel);
            report["trainer"] = {{"available", trainer.error.empty()}, {"version", trainer.version},
                {"path", trainer.path}, {"bundled", trainer.bundled}, {"error", trainer.error}};
            report["dataset"]["validation_available"] = hg::IsDir((r.project + "/validation").c_str());
            return 0;
        }
        ProjectInfo validation;
        auto &quality = options.quality;
        if (options.qa) {
            const auto root = hg::PathJoin(r.project, "validation");
            if (quality.split == "auto") quality.split = hg::IsDir(root.c_str()) ? "validation" : "training";
            if (quality.split == "validation") {
                TrainingRequest ref = r;
                ref.project = root;
                ref.layout = Layout::colmap;
                ref.masks = false;
                ref.validation_only = true;
                require(within_tree(resolved_path(r.project), resolved_path(root)), "Missing or external validation directory.");
                validation = inspect_project(ref, cancel);
                if (!validation.error.empty()) throw std::runtime_error("Invalid validation project. " + validation.error);
                std::set<Path> paths;
                for (const auto &v : info.views) paths.insert(v.image);
                for (const auto &v : validation.views)
                    require(!paths.count(v.image), "Validation view is also in the training set.");
            }
            require(info.selected == Layout::colmap, "Quality checks require COLMAP camera poses.");
            check_quality(quality, quality.split == "validation" ? validation : info);
        }
        if (options.sphere) check_radius(options.bg, info, validation);
        r.collect_geometry = false;
        Path current = options.model;
        {
            Document doc(reducer);
            if (options.mode == "train") {
                r.destination = output + "/trained.ply";
                report["parameters"] = {{"iterations", r.iterations}, {"sh_degree", r.degree},
                    {"max_gaussians", r.budget}, {"downscale", r.downscale}, {"device", options.device},
                    {"center", r.center}, {"use_masks", r.masks}};
                const auto before = elapsed();
                doc.train(r);
                try { wait(doc, "training", &options); }
                catch (...) {
                    const auto status = doc.training_status();
                    save(output + "/trainer.log", status.log);
                    if (!status.backend.empty() && !options.accepts(status.backend)) {
                        report["training"] = {{"backend", status.backend}, {"last_reported_step", status.step}};
                        report["error"] = "The trainer did not use the requested device.";
                        return 3;
                    }
                    throw;
                }
                const auto s = doc.training_status();
                current = r.destination;
                report["trained_ply"] = current;
                report["training"] = {{"version", s.version}, {"executable", s.executable}, {"backend", s.backend},
                    {"elapsed_seconds", elapsed() - before}, {"last_reported_step", s.step}, {"exit_code", s.exit_code},
                    {"splats", doc.original->count}, {"sh_degree", doc.original->degree}, {"bytes", doc.source_bytes}};
                if (s.step) report["training"]["last_loss"] = s.loss;
                save(output + "/trainer.log", s.log);
                if (!options.accepts(s.backend)) {
                    report["error"] = "The trainer did not use the requested device.";
                    return 3;
                }
            } else {
                doc.open(current);
                wait(doc, "loading");
            }
            if (options.optimize) {
                doc.recipe = options.recipe;
                if (doc.recipe.degree < 0) doc.recipe.degree = int(doc.original->degree);
                require(doc.recipe.degree <= int(doc.original->degree), "Cannot increase SH degree.");
                doc.optimize();
                wait(doc, "optimization");
                if (!doc.optimized) throw std::runtime_error("Optimization produced no result.");
                doc.show_result = true;
                current = output + "/optimized.ply";
                doc.export_as(current);
                wait(doc, "export");
                report["optimized_ply"] = current;
            }
        }
        check();
        if (options.sphere) {
            progress("background");
            report["background"] = materialize(options.bg, info, current, output, cancel);
            current = output + "/composite.ply";
        }
        report["model"] = current;
        if (hg::ends_with(current, ".ply", hg::insensitive))
            report["ply_coordinate_system"] = "RDF";
        {
            const auto model = read_splats(current);
            report["capture"] = {{"splats", model.count}, {"sh_degree", model.sh_degree},
                {"bytes", hg::GetFileInfo(current.c_str()).size}};
            if (options.hgs) {
                progress("encoding");
                WorkDirectory work(output);
                const auto file = work.file("preview.hgs");
                write_hgs(model, file, false);
                if (read_splats(file).count != model.count || !publish(file, output + "/preview.hgs"))
                    throw std::runtime_error("HGS2 verification or publication failed.");
                report["hgs"] = output + "/preview.hgs";
            }
        }
        if (options.qa) {
            progress("quality");
            report["quality"] = measure(quality, quality.split == "validation" ? validation : info,
                current, output, assets, cancel);
            if (!report["quality"].at("passed").get<bool>()) {
                report["error"] = "Quality thresholds failed. Inspect the per-view comparisons.";
                return 3;
            }
        }
        check();
        return 0;
    }
};
} // namespace

int train_cli(const std::vector<std::string> &args, const Path &assets, const Path &reducer) {
    hg::set_log_hook([](const char *msg, int level, const char *, void *) {
        if (level & (hg::LL_Warning | hg::LL_Error)) std::cerr << msg << '\n';
    }, nullptr);
    std::signal(SIGINT, interrupt);
    TrainingJob job;
    int code = 1;
    try {
        if (args.size() == 1 && args[0] == "--train-example") {
            std::cout << dump({{"version", 1}, {"project", "capture"}, {"output_dir", "quick-check"},
                {"training", {{"preset", "quick"}, {"device", "auto"}}},
                {"export_hgs", true}, {"quality", {{"split", "auto"}, {"views", 6}, {"width", 512}}}}, 2) << std::endl;
            return 0;
        }
        if (args.size() == 1 && args[0] == "--train-schema") {
            const auto schema = hg::PathJoin(resources(), "train.schema.json");
            if (!hg::IsFile(schema.c_str())) throw std::runtime_error("Missing training schema.");
            std::cout << hg::FileToString(schema.c_str(), true) << std::endl;
            return 0;
        }
        require(args.size() == 2 && (args[0] == "--train" || args[0] == "--train-json"),
            "Usage: --train job.json | --train - | --train-json JSON | --train-example | --train-schema");
        Path base = hg::GetCurrentWorkingDirectory(), source;
        if (args[0] == "--train-json") source = args[1];
        else if (args[1] == "-") source.assign(std::istreambuf_iterator<char>(std::cin), {});
        else {
            const auto file = hg::GetAbsolutePath(args[1]);
            require(!file.empty() && hg::IsFile(file.c_str()), "Cannot read job: " + args[1]);
            base = hg::GetFilePath(file);
            source = hg::FileToString(file.c_str(), true);
        }
        const auto spec = Json::parse(source);
        Options options(spec, base);
        code = job.run(options, spec, assets, reducer);
    } catch (const Json::exception &e) {
        job.report["error"] = e.what();
        code = job.stage == "parse" ? 2 : 1;
    } catch (const std::invalid_argument &e) {
        job.report["error"] = e.what();
        code = 2;
    } catch (const std::exception &e) { job.report["error"] = e.what(); }
    job.stop();
    if (job.cancel || interrupted) {
        code = 4;
        job.report["error"] = "Canceled or timed out.";
    }
    job.report["ok"] = code == 0;
    job.report["exit_code"] = code;
    job.report["stage"] = code ? job.stage : "complete";
    job.report["elapsed_seconds"] = job.elapsed();
    if (!job.output.empty()) {
        job.progress(code ? "failed" : "complete", {{"exit_code", code}});
        try { save(job.output + "/manifest.json", dump(job.report, 2)); }
        catch (const std::exception &e) {
            job.report["error"] = e.what();
            job.report["ok"] = false;
            job.report["exit_code"] = code = 1;
        }
    }
    std::cout << dump(job.report) << std::endl;
    return code;
}

} // namespace viewer
