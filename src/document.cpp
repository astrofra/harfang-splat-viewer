#include "document.h"
#include "reducer.h"
#include "splat_io.h"
#include "work_directory.h"

#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <chrono>
#include <cmath>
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

struct Job {
    Operation operation;
    std::string source, destination, reducer, error, output;
    size_t source_bytes = 0;
    uint32_t count = 0, degree = 0;
    Recipe recipe;
    std::shared_ptr<WorkDirectory> folder;
    std::shared_ptr<WorkDirectory> result_folder;
    std::unique_ptr<const TrainingRequest> request;
    TrainingProgress progress;
    hg::TrackballController first_camera;
    float first_fov = vertical_fov;
    std::string colmap_project;
    bool has_training_view = false;
    bool recoverable = false, unverified = false;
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

    void read_camera(const ProjectInfo &info) {
        if (info.selected == Layout::colmap && info.first_fov > 0.f && info.first_fov < hg::Pi) {
            // Look down the first optical axis, with COLMAP's negative Y pointing up.
            // Preserve the saved coordinate frame, even when distant sky splats dominate the bounds.
            const auto &p = info.first_pose;
            const auto &c = info.point_center;
            hg::Quaternion rotation(float(-p[1]), float(-p[2]), float(-p[3]), float(p[0]));
            if (hg::Len(rotation) > 0.f) {
                rotation = hg::Normalize(rotation);
                const auto eye = hg::Rotate(rotation, hg::Vec3(float(-p[4]), float(-p[5]), float(-p[6])));
                const auto forward = hg::Rotate(rotation, hg::Vec3(0, 0, 1));
                const float distance = hg::Dot(hg::Vec3(float(c[0]), float(c[1]), float(c[2])) - eye, forward);
                if (std::isfinite(distance) && distance > 0.f) {
                    first_camera = hg::TrackballController(eye + forward * distance, distance,
                        rotation * hg::Quaternion(0, 0, 1, 0));
                    first_fov = info.first_fov;
                    has_training_view = true;
                }
            }
        }
    }

    void train() {
        const auto &r = *request;
        const auto info = inspect_project(r, canceled);
        if (!info.error.empty()) throw std::runtime_error(info.error);
        check_destination(r.project, destination);
        if (!r.center) read_camera(info);
        if (canceled) return;
        progress.phase = "Checking OpenSplat";
        const auto tool = probe_trainer(r, canceled);
        check_options(tool, r);
        if (canceled) return;
        const auto parent = hg::GetFilePath(destination);
        result_folder = std::make_shared<WorkDirectory>(parent);
        output = result_folder->file("result.ply");
        {
            // OpenSplat may clean cache siblings of project/. Give it a parent all its own.
            WorkDirectory work(parent);
            progress.phase = "Preparing files";
            stage_project(r, work.file("project"), canceled);
            if (canceled) return;
            run_trainer(r, tool, work.path, progress, canceled);
            if (canceled) return;
            progress.phase = "Verifying PLY";
            if (!publish(work.file("result.ply"), output))
                throw std::runtime_error("Missing result.ply. Check OpenSplat output and available disk space.");
        }
        if (canceled) return;
        uint64_t bytes = 0;
        const auto vertices = check_training_ply(output, r.degree, bytes);
        if (vertices > import_limit(r.degree) || bytes > (1ull << 30)) {
            recoverable = unverified = true;
            throw std::runtime_error("Complete PLY exceeds the SDK limits. Its contents cannot be validated. Reduce the budget for a preview.");
        }
        source_bytes = size_t(bytes);
        if (canceled) return;
        auto data = read_splats(output);
        if (!data.count || data.count != vertices || data.sh_degree != uint32_t(r.degree))
            throw std::runtime_error("OpenSplat returned an unexpected count or SH degree.");
        if (canceled) return;
        recoverable = true;
        progress.phase = "Preparing preview";
        folder = std::make_shared<WorkDirectory>();
        const auto preview = folder->file("preview.hgs");
        write_hgs(data, preview, false);
        data = {};
        if (canceled) return;
        next->backing = folder;
        std::string message;
        if (!next->prepare(preview, message) || next->count != vertices || next->degree != uint32_t(r.degree))
            throw std::runtime_error("Failed to verify the HGS2 preview. " + message);
        progress.phase = "Saving";
    }

    void run() {
        try {
            if (operation == Operation::training) {
                train();
            } else if (operation == Operation::recovering) {
                stage = "Copying and verifying PLY";
                check_destination(request->project, destination);
                folder = std::make_shared<WorkDirectory>(hg::GetFilePath(destination));
                output = folder->file("copy.ply");
                copy_checked(source, output, canceled, true);
            } else if (operation == Operation::exporting) {
                export_file();
            } else {
                folder = std::make_shared<WorkDirectory>();
                output = folder->file("preview.hgs");
                if (operation == Operation::opening) {
                    if (!colmap_project.empty()) {
                        stage = "Reading COLMAP camera";
                        TrainingRequest r;
                        r.project = colmap_project;
                        r.layout = Layout::colmap;
                        r.masks = false;
                        const auto info = inspect_project(r, canceled);
                        if (!info.error.empty()) throw std::runtime_error(info.error);
                        read_camera(info);
                        if (!has_training_view) throw std::runtime_error("Cannot frame the reconstruction from its first camera.");
                    }
                    if (!canceled) import_source();
                }
                else if (operation == Operation::optimizing) optimize();
                if (!canceled) {
                    stage = "Checking preview";
                    next->backing = folder;
                    if (!next->prepare(output, error) && error.empty())
                        error = "Cannot load the generated HGS2 preview.";
                }
            }
        } catch (const std::exception &e) {
            error = std::string(operation == Operation::training ? progress.phase.load() : stage.load()) + " failed.\n" + e.what();
        }
        done = true;
    }
};

Document::Document(std::string executable) : reducer(std::move(executable)) {}
Document::~Document() {
    // On quit, a recoverable PLY stays at the exact location shown in the recovery dialog.
    job.reset();
    if (recovery) recovery->path.clear();
}

void Document::start(Operation operation, const std::string &file, const std::string &colmap_project) {
    if (busy() || (operation != Operation::opening && !original)) return;
    error.clear();
    notice.clear();
    auto task = std::make_unique<Job>();
    task->operation = operation;
    task->colmap_project = colmap_project;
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
    launch(std::move(task));
}

void Document::launch(std::unique_ptr<Job> task) {
    try {
        task->worker = std::thread(&Job::run, task.get());
        job = std::move(task);
    } catch (const std::exception &e) {
        error = std::string("Cannot start the worker. ") + e.what();
    }
}

void Document::train(const TrainingRequest &r) {
    if (busy() || recovery) return;
    error.clear();
    notice.clear();
    training_summary.clear();
    last_training = {};
    auto task = std::make_unique<Job>();
    task->operation = Operation::training;
    task->request = std::make_unique<const TrainingRequest>(r);
    task->destination = r.destination;
    task->next = std::make_unique<Capture>();
    launch(std::move(task));
}

bool Document::training() const { return job && job->operation == Operation::training; }
TrainingStatus Document::training_status() const { return training() ? job->progress.snapshot() : last_training; }
std::string Document::recovery_file() const { return recovery ? recovery->file("result.ply") : ""; }

void Document::discard_recovered() {
    if (busy()) return;
    recovery.reset();
    unverified = false;
    recovery_project.clear();
}

void Document::save_recovered(const std::string &file) {
    if (busy() || !recovery) return;
    error.clear();
    auto task = std::make_unique<Job>();
    task->operation = Operation::recovering;
    TrainingRequest r;
    r.project = recovery_project;
    task->request = std::make_unique<const TrainingRequest>(r);
    task->destination = file;
    task->source = recovery_file();
    launch(std::move(task));
}

void Document::open(const std::string &file, const std::string &project) { start(Operation::opening, file, project); }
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
    has_training_view = false;
    training_summary.clear();
    source_bytes = 0;
}

void Document::training_view() {
    if (!original || !has_training_view) return;
    auto &camera = original->camera;
    camera.motion.reset();
    first_camera.min_distance = std::min(camera.radius, first_camera.distance) * 0.01f;
    first_camera.max_distance = std::max(camera.radius * 100.f, first_camera.distance * 2.f);
    camera.orbit = first_camera;
    camera.colmap_view = true;
    camera.fov = first_fov;
}

void Document::reset_recipe() {
    recipe = {};
    if (original) recipe.degree = int(original->degree);
}

const char *Document::stage() const {
    if (!job) return "";
    return job->canceled ? "Canceling" : training() ? job->progress.phase.load() : job->stage.load();
}

double Document::elapsed() const {
    return job ? std::chrono::duration<double>(Clock::now() - job->started).count() : 0.;
}

Operation Document::poll(float aspect) {
    if (!job || !job->done) return Operation::idle;
    const auto seconds = elapsed();
    if (training()) last_training = training_status();
    auto completed = std::move(job);
    completed->worker.join();
    if (completed->canceled) {
        notice = "Canceled";
        return Operation::idle;
    }
    if (completed->operation == Operation::training) {
        if (completed->error.empty() && !publish(completed->output, completed->destination))
            completed->error = "Saving failed. Choose a new filename in a writable folder.";
        if (!completed->error.empty() && completed->recoverable) {
            recovery = completed->result_folder;
            unverified = completed->unverified;
            recovery_project = completed->request->project;
        }
        if (completed->error.empty()) {
            completed->source = completed->destination;
            completed->operation = Operation::opening;
            const auto &result = *completed->next;
            notice = "Trained " + format_count(result.count) + " splats   /   SH " + std::to_string(result.degree) +
                "   /   " + std::to_string(int(seconds)) + " s";
            if (!last_training.backend.empty()) notice += "   /   " + last_training.backend;
            training_summary = notice + "\n" + completed->destination;
            if (result.count > uint32_t(completed->request->budget))
                training_summary += "\nThe trainer exceeded the budget. Use Optimize to reduce the capture.";
        }
    }
    if (!completed->error.empty()) {
        error = completed->error;
        return Operation::idle;
    }
    if (completed->operation == Operation::exporting || completed->operation == Operation::recovering) {
        if (!publish(completed->output, completed->destination)) {
            error = "Cannot save the export. Choose a new filename in a writable folder.";
            return Operation::idle;
        }
        notice = "Saved " + hg::CutFilePath(completed->destination);
        if (completed->operation == Operation::recovering) discard_recovered();
    } else {
        completed->next->attach(aspect);
        if (completed->operation == Operation::opening) {
            path = completed->source;
            source_bytes = completed->source_bytes;
            original = std::move(completed->next);
            first_camera = completed->first_camera;
            first_fov = completed->first_fov;
            has_training_view = completed->has_training_view;
            optimized.reset();
            applied = {};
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
