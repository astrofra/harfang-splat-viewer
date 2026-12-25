#pragma once

#include <atomic>
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace viewer {

enum class Layout { automatic, nerfstudio, colmap, opensfm, openmvg };
const char *layout_name(Layout layout);

struct TrainingRequest {
    std::string executable, project, destination;
    Layout layout = Layout::automatic;
    int iterations = 30000, downscale = 1, degree = 3, budget = 1000000;
    bool cpu = false, center = false, masks = true;
    bool collect_geometry = false, validation_only = false;
};

struct ColmapView {
    std::string image;
    uint64_t width = 0, height = 0;
    double fx = 0, fy = 0, cx = 0, cy = 0;
    bool distorted = false;
    std::array<double, 7> pose{}; // World-to-camera quaternion WXYZ, translation
};

struct ProjectInfo {
    std::vector<Layout> layouts;
    std::vector<ColmapView> views;
    std::vector<std::array<float, 3>> seeds;
    Layout selected = Layout::automatic;
    uint64_t images = 0, points = 0, input_bytes = 0, output_bytes = 0, preview_bytes = 0;
    std::string warning, error;
    std::array<double, 7> first_pose{}; // COLMAP world-to-camera WXYZ, T
    std::array<double, 3> point_center{};
    float first_fov = 0;
};

struct Trainer {
    std::string path, version, help, error;
    bool bundled = false;
};

struct TrainingStatus {
    std::string executable, version, command, backend, log;
    int step = 0, iterations = 0, images = 0, image_total = 0;
    double loss = 0;
    int64_t exit_code = -1;
};

struct TrainingProgress {
    std::atomic<const char *> phase{"Checking project"};
    mutable std::mutex mutex;
    TrainingStatus value;
    TrainingStatus snapshot() const;
};

uint32_t import_limit(int degree);
std::vector<std::string> training_args(const TrainingRequest &request);
Trainer probe_trainer(const TrainingRequest &request, const std::atomic<bool> &cancel);
void check_options(const Trainer &tool, const TrainingRequest &request);
ProjectInfo inspect_project(const TrainingRequest &request, const std::atomic<bool> &cancel);
void check_destination(const std::string &project, const std::string &destination);
void check_space(const TrainingRequest &request, const ProjectInfo &info);
void stage_project(const TrainingRequest &request, const std::string &target, const std::atomic<bool> &cancel);
void run_trainer(const TrainingRequest &request, const Trainer &tool, const std::string &directory,
    TrainingProgress &progress, const std::atomic<bool> &cancel);
void copy_checked(const std::string &from, const std::string &to, const std::atomic<bool> &cancel, bool compare);
uint64_t convert_training_ply(const std::string &source, const std::string &destination, int degree,
    uint64_t &bytes, const std::atomic<bool> &cancel);

} // namespace viewer
