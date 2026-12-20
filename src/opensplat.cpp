#include "opensplat.h"
#include "trainer_process.h"
#include "training_files.h"
#include "work_directory.h"

#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace viewer {

TrainingStatus TrainingProgress::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex);
    return value;
}

uint32_t import_limit(int degree) {
    if (degree < 1 || degree > 3) throw std::runtime_error("Choose SH degree 1, 2 or 3.");
    return std::min(2097152u, (512u << 20) / (64u + 16u * degree * (degree + 2)));
}

std::vector<std::string> training_args(const TrainingRequest &r) {
    if (r.iterations < 1) throw std::runtime_error("Iterations must be positive.");
    if (r.downscale != 1 && r.downscale != 2 && r.downscale != 4)
        throw std::runtime_error("Image downscale must be 1, 2 or 4.");
    if (r.budget < 1 || uint32_t(r.budget) > import_limit(r.degree))
        throw std::runtime_error("Gaussian budget must be between 1 and " + std::to_string(import_limit(r.degree)) + ".");
    std::vector<std::string> args{"project", "-o", "result.ply", "-n", std::to_string(r.iterations),
        "-d", std::to_string(r.downscale), "--sh-degree", std::to_string(r.degree), "--max-gaussians", std::to_string(r.budget)};
    if (r.cpu) args.push_back("--cpu");
    if (r.center) args.push_back("--center");
    if (!r.masks) args.push_back("--no-masks");
    return args;
}

namespace {
bool absolute_executable(const std::string &path) {
#ifdef _WIN32
    return path.size() >= 3 && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
#else
    return !path.empty() && path.front() == '/';
#endif
}

std::string environment(const char *key) {
#ifdef _WIN32
    const auto value = _wgetenv(hg::utf8_to_wchar(key).c_str());
    return value ? hg::wchar_to_utf8(value) : "";
#else
    const auto value = std::getenv(key);
    return value ? value : "";
#endif
}

std::string find_executable(const TrainingRequest &r, bool &bundled) {
    if (!r.executable.empty()) return r.executable;
    auto override_path = environment("VIEWER_OPENSPLAT");
    if (!override_path.empty()) return override_path;
#ifdef _WIN32
    const char delimiter = ';';
    const char *name = "opensplat.exe";
    const char *relative = "tools/opensplat/opensplat.exe";
#else
    const char delimiter = ':';
    const char *name = "opensplat";
    const char *relative = "../Helpers/OpenSplat.app/Contents/MacOS/opensplat";
#endif
    const auto app = application_directory();
    if (!app.empty()) {
        const auto candidate = hg::PathJoin(app, relative);
        if (hg::IsFile(candidate.c_str())) {
            bundled = true;
            return candidate;
        }
#ifdef __APPLE__
        // Keep accepting a manually installed helper from earlier builds.
        const auto standalone = hg::PathJoin(app, "../Helpers/opensplat");
        if (hg::IsFile(standalone.c_str())) return standalone;
#endif
    }
    std::istringstream paths(environment("PATH"));
    const auto root = r.project.empty() ? "" : resolved_path(r.project);
    std::string dir;
    while (std::getline(paths, dir, delimiter)) {
        if (!absolute_executable(dir)) continue;
        const auto candidate = hg::PathJoin(dir, name);
        if (!hg::IsFile(candidate.c_str())) continue;
        const auto real = resolved_path(candidate);
        if (!real.empty() && (root.empty() || !within_tree(root, real))) return real;
    }
#ifdef VIEWER_OPENSPLAT_DEFAULT
    if (hg::IsFile(VIEWER_OPENSPLAT_DEFAULT)) return VIEWER_OPENSPLAT_DEFAULT;
#endif
    return {};
}

void append_log(std::string &log, const char *data, size_t count) {
    log.append(data, count);
    if (log.size() > 65536) log.erase(0, log.size() - 65536);
}

void parse_line(const std::string &line, TrainingProgress &progress) {
    auto &s = progress.value;
    for (const char *name : {"CUDA", "MPS", "CPU"})
        if (line.find(std::string("Using ") + name) != std::string::npos) s.backend = name;
    int i, total;
    double loss;
    char sep;
    std::istringstream stream(line);
    stream.imbue(std::locale::classic());
    std::string first, second;
    stream >> first;
    if (first == "Step" && stream >> i >> sep >> loss && sep == ':' && i > 0 && std::isfinite(loss)) {
        s.step = i;
        s.loss = loss;
        progress.phase = "Training";
    } else if (first == "Preprocessing" && stream >> second >> i >> sep >> total && second == "images" &&
            sep == '/' && i >= 0 && total > 0 && !s.step) {
        s.images = i;
        s.image_total = total;
        progress.phase = "Preprocessing images";
    }
}
} // namespace

Trainer probe_trainer(const TrainingRequest &r, const std::atomic<bool> &cancel) {
    Trainer tool;
    try {
        tool.path = find_executable(r, tool.bundled);
        if (tool.path.empty()) throw std::runtime_error("Locate OpenSplat or set VIEWER_OPENSPLAT to its absolute path.");
        if (!absolute_executable(tool.path) || !hg::IsFile(tool.path.c_str()))
            throw std::runtime_error("Expected an absolute path to the OpenSplat executable.");
        const auto directory = hg::GetFilePath(tool.path);
        auto probe = [&](const char *arg) {
            std::string text;
            // Loading the bundled runtime for the first time can be slow on a busy disk.
            const auto code = trainer_process(tool.path, {arg}, directory, cancel, tool.bundled ? 30 : 10,
                [&](const char *data, size_t n) { append_log(text, data, n); });
            if (code || text.empty()) throw std::runtime_error(std::string(arg) + " failed (exit " +
                std::to_string(code) + "). Check OpenSplat and its runtime libraries. " + text.substr(0, 400));
            return text;
        };
        tool.version = probe("--version");
        tool.version = tool.version.substr(0, std::min<size_t>(160, tool.version.find_first_of("\r\n")));
        if (tool.version.find_first_of("0123456789") == std::string::npos)
            throw std::runtime_error("OpenSplat did not report a version number.");
        tool.help = probe("--help");
    } catch (const std::exception &e) {
        tool.error = e.what();
    }
    return tool;
}

void check_options(const Trainer &tool, const TrainingRequest &r) {
    if (!tool.error.empty()) throw std::runtime_error(tool.error);
    for (const auto &arg : training_args(r)) {
        if (arg.front() != '-') continue;
        size_t pos = 0;
        for (;;) {
            pos = tool.help.find(arg, pos);
            if (pos == std::string::npos) throw std::runtime_error("This OpenSplat build lacks " + arg + ".");
            const size_t end = pos + arg.size();
            if ((!pos || std::isspace(static_cast<unsigned char>(tool.help[pos - 1]))) &&
                (end == tool.help.size() || std::string(" \t\r\n,=").find(tool.help[end]) != std::string::npos)) break;
            pos = end;
        }
    }
}

void run_trainer(const TrainingRequest &r, const Trainer &tool, const std::string &directory,
        TrainingProgress &progress, const std::atomic<bool> &cancel) {
    check_options(tool, r);
    const auto args = training_args(r);
    auto &s = progress.value;
    {
        std::lock_guard<std::mutex> lock(progress.mutex);
        s.executable = tool.path;
        s.version = tool.version;
        s.iterations = r.iterations;
        for (const auto &a : args) s.command += " " + a;
    }
    progress.phase = "Starting OpenSplat";
    std::string line;
    const auto code = trainer_process(tool.path, args, directory, cancel, 0, [&](const char *bytes, size_t n) {
        std::lock_guard<std::mutex> lock(progress.mutex);
        append_log(s.log, bytes, n);
        for (size_t i = 0; i < n; ++i) {
            if (bytes[i] == '\r' || bytes[i] == '\n') {
                if (!line.empty()) parse_line(line, progress);
                line.clear();
            } else if (line.size() < 4096) line += bytes[i];
        }
    });
    std::lock_guard<std::mutex> lock(progress.mutex);
    s.exit_code = code;
    if (!line.empty()) parse_line(line, progress);
    if (code) {
        const auto text = hg::tolower(s.log);
        const bool memory = text.find("out of memory") != std::string::npos ||
            text.find("allocat") != std::string::npos || text.find("cudamalloc") != std::string::npos;
        throw std::runtime_error("OpenSplat exited with code " + std::to_string(code) +
            (memory ? ". Increase Image downscale, lower Gaussian budget or try CPU (slower)." :
            ". Check Details and the trainer's runtime libraries before retrying."));
    }
}

} // namespace viewer
