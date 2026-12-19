#include "document.h"
#include "reducer.h"
#include "splat_io.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <thread>

namespace viewer {

using Clock = std::chrono::steady_clock;

uint32_t Recipe::target(uint32_t available) const {
    return max_splats > 0 ? std::min(uint32_t(max_splats), available) : available;
}

void Recipe::set_percent(float percent, uint32_t available) {
    max_splats = percent >= 100 ? 0 : std::max(1, int(double(available) * std::max(0.f, percent) / 100. + .5));
}

static std::string temp_root() {
#ifdef _WIN32
    wchar_t path[MAX_PATH + 1];
    const auto length = GetTempPathW(MAX_PATH + 1, path);
    if (!length || length > MAX_PATH) throw std::runtime_error("Cannot locate the temporary folder.");
    return hg::wchar_to_utf8(path);
#else
    const char *path = std::getenv("TMPDIR");
    return path && *path ? path : "/tmp";
#endif
}

struct WorkDirectory {
    std::string path;

    explicit WorkDirectory(const std::string &parent = temp_root()) {
        std::random_device random;
        for (int attempt = 0; attempt < 8; ++attempt) {
            path = hg::PathJoin(parent, ".harfang-splat-" + std::to_string(random()) + "-" + std::to_string(random()));
            if (hg::MkDir(path.c_str(), 0700)) return;
        }
        throw std::runtime_error("Cannot create a working folder in " + parent + ". Check write permissions.");
    }
    ~WorkDirectory() { hg::RmTree(path.c_str()); }
    std::string file(const char *name) const { return hg::PathJoin(path, name); }
};

// Atomic publication of a new file also protects the original through symlinks and hard links.
static bool publish(const std::string &from, const std::string &to) {
#ifdef _WIN32
    return MoveFileW(hg::utf8_to_wchar(from).c_str(), hg::utf8_to_wchar(to).c_str()) != 0;
#else
    return renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0;
#endif
}

struct Job {
    Operation operation;
    std::string source, destination, reducer, error, output;
    size_t source_bytes = 0;
    uint32_t count = 0, degree = 0;
    Recipe recipe;
    std::shared_ptr<WorkDirectory> folder;
    std::unique_ptr<Capture> next;
    Clock::time_point started = Clock::now();
    std::atomic<const char *> stage{"Preparing"};
    std::atomic<bool> canceled{false}, done{false};
    std::thread worker;

    ~Job() {
        canceled = true;
        if (worker.joinable()) worker.join();
    }

    void copy_hgs() {
        hg::ScopedFile in(hg::Open(source.c_str(), true)), out(hg::OpenWrite(output.c_str()));
        if (!in || !out) throw std::runtime_error("Cannot copy the HGS2 file.");
        size_t remaining = hg::GetSize(in);
        if (!remaining || remaining > hg::GaussianSplatMaxNativeBytes)
            throw std::runtime_error("Invalid HGS2 size. The maximum is 512 MiB.");
        std::vector<char> buffer(1024 * 1024);
        while (remaining && !canceled) {
            const size_t n = std::min(buffer.size(), remaining);
            if (hg::Read(in, buffer.data(), n) != n || hg::Write(out, buffer.data(), n) != n)
                throw std::runtime_error("Cannot copy HGS2 data. Check free disk space.");
            remaining -= n;
        }
    }

    void import_source() {
        stage = "Reading capture";
        const auto info = hg::GetFileInfo(source.c_str());
        if (!info.is_file) throw std::runtime_error("File not found: " + source);
        source_bytes = info.size;
        if (hg::ends_with(source, ".hgs", hg::insensitive)) {
            copy_hgs();
        } else {
            auto data = read_splats(source);
            if (canceled) return;
            stage = "Preparing preview";
            write_hgs(data, output, false);
        }
    }

    void optimize() {
        stage = "Reading original";
        auto data = read_splats(source);
        if (canceled) return;
        const auto target = recipe.target(data.count);
        const auto sh = uint32_t(recipe.degree);
        const bool merge = !recipe.uniform && target < data.count;
        stage = "Selecting splats";
        select_splats(data, merge ? data.count : target, sh);
        if (merge && !canceled) {
            WorkDirectory work;
            stage = "Preparing GaussSimplify";
            write_ply(data, work.file("input.ply"), canceled);
            if (canceled) return;
            const auto provenance = data.source_count;
            const bool aa = data.antialiased, normalized = data.normalized;
            data = {}; // Release the potentially large CPU buffers before the child starts.
            stage = "Running GaussSimplify";
            run_reducer(reducer, work.path, target, sh, canceled);
            if (canceled) return;
            stage = "Checking GaussSimplify output";
            data = read_splats(work.file("output.ply"));
            if (data.count > target || data.sh_degree != sh)
                throw std::runtime_error("GaussSimplify returned an unexpected count or SH degree.");
            data.source_count = provenance;
            data.antialiased = aa;
            data.normalized = normalized;
        }
        if (canceled) return;
        stage = "Encoding HGS2";
        write_hgs(data, output, recipe.quantized);
    }

    void export_file() {
        const bool ply = hg::ends_with(destination, ".ply", hg::insensitive);
        if (!ply && !hg::ends_with(destination, ".hgs", hg::insensitive))
            throw std::runtime_error("Choose .hgs or .ply for export.");
        if (hg::Exists(destination.c_str()))
            throw std::runtime_error("This file already exists. Choose a new name to keep the existing file intact.");
        folder = std::make_shared<WorkDirectory>(hg::GetFilePath(destination));
        output = folder->file(ply ? "export.ply" : "export.hgs");
        stage = "Writing export";
        if (ply)
            write_ply(read_splats(source), output, canceled);
        else
            copy_hgs();
        if (canceled) return;
        stage = "Verifying export";
        const auto check = read_splats(output);
        if (check.count != count || check.sh_degree != degree)
            throw std::runtime_error("Export verification failed. The count or SH degree changed.");
    }

    void run() {
        try {
            if (operation == Operation::exporting) {
                export_file();
            } else {
                folder = std::make_shared<WorkDirectory>();
                output = folder->file("preview.hgs");
                if (operation == Operation::opening) import_source();
                else optimize();
                if (!canceled) {
                    stage = "Checking preview";
                    next->backing = folder;
                    if (!next->prepare(output, error) && error.empty())
                        error = "Cannot load the generated HGS2 preview.";
                }
            }
        } catch (const std::exception &e) {
            error = std::string(stage.load()) + " failed.\n" + e.what();
        }
        done = true;
    }
};

Document::Document(std::string executable) : reducer(std::move(executable)) {}
Document::~Document() = default;

void Document::start(Operation operation, const std::string &file) {
    if (busy() || (operation != Operation::opening && !original)) return;
    error.clear();
    notice.clear();
    auto task = std::make_unique<Job>();
    task->operation = operation;
    task->recipe = recipe;
    task->reducer = reducer;
    if (operation == Operation::exporting) {
        task->source = selected()->path;
        task->destination = file;
        task->count = selected()->count;
        task->degree = selected()->degree;
    } else {
        task->source = operation == Operation::opening ? file : original->path;
        task->next = std::make_unique<Capture>();
    }
    try {
        task->worker = std::thread(&Job::run, task.get());
        job = std::move(task);
    } catch (const std::exception &e) {
        error = std::string("Cannot start the worker. ") + e.what();
    }
}

void Document::open(const std::string &file) { start(Operation::opening, file); }
void Document::optimize() { start(Operation::optimizing, {}); }
void Document::export_as(const std::string &file) { start(Operation::exporting, file); }
void Document::cancel() { if (job) job->canceled = true; }

void Document::close() {
    job.reset(); // Join before releasing either backing file.
    original.reset();
    optimized.reset();
    path.clear();
    notice.clear();
    error.clear();
    show_result = false;
    source_bytes = 0;
}

void Document::reset_recipe() {
    recipe = {};
    if (original) recipe.degree = int(original->degree);
}

const char *Document::stage() const {
    if (!job) return "";
    return job->canceled ? "Canceling" : job->stage.load();
}

double Document::elapsed() const {
    return job ? std::chrono::duration<double>(Clock::now() - job->started).count() : 0.;
}

Operation Document::poll(float aspect) {
    if (!job || !job->done) return Operation::idle;
    auto completed = std::move(job);
    if (completed->canceled) {
        notice = "Canceled";
        return Operation::idle;
    }
    if (!completed->error.empty()) {
        error = completed->error;
        return Operation::idle;
    }
    if (completed->operation == Operation::exporting) {
        if (!publish(completed->output, completed->destination)) {
            error = "Cannot save the export. Choose a new filename in a writable folder.";
            return Operation::idle;
        }
        notice = "Saved " + hg::CutFilePath(completed->destination);
    } else {
        completed->next->attach(aspect);
        if (completed->operation == Operation::opening) {
            path = completed->source;
            source_bytes = completed->source_bytes;
            original = std::move(completed->next);
            optimized.reset();
            show_result = false;
            reset_recipe();
        } else {
            optimized = std::move(completed->next);
            applied = completed->recipe;
            show_result = true;
        }
    }
    return completed->operation;
}

} // namespace viewer
