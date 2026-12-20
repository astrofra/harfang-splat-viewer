#pragma once

#include "capture.h"
#include "opensplat.h"

namespace viewer {

struct Recipe {
    int max_splats = 0, degree = 0;
    bool uniform = false, quantized = true;

    uint32_t target(uint32_t available) const;
    void set_percent(float percent, uint32_t available);
};

enum class Operation { idle, opening, optimizing, exporting, training, recovering };

struct Job;

// Only poll() publishes a new scene, on the render thread.
class Document {
public:
    explicit Document(std::string reducer);
    ~Document();

    void open(const std::string &path, const std::string &colmap_project = {});
    void optimize();
    void export_as(const std::string &path);
    void train(const TrainingRequest &request);
    bool training() const;
    TrainingStatus training_status() const;
    void save_recovered(const std::string &file);
    void discard_recovered();
    std::string recovery_file() const;
    bool unverified = false;
    std::string training_summary;
    bool has_training_view = false;
    void training_view();
    void cancel();
    void close();
    Operation poll(float aspect);
    bool busy() const { return bool(job); }
    const char *stage() const;
    double elapsed() const;
    Capture *selected() const { return show_result ? optimized.get() : original.get(); }
    void reset_recipe();

    std::unique_ptr<Capture> original, optimized;
    std::string path, error, notice;
    size_t source_bytes = 0;
    Recipe recipe, applied;
    bool show_result = false;

private:
    std::string reducer;
    std::unique_ptr<Job> job;
    std::shared_ptr<WorkDirectory> recovery;
    std::string recovery_project;
    TrainingStatus last_training;
    hg::TrackballController first_camera;
    float first_fov = vertical_fov;
    void launch(std::unique_ptr<Job> task);
    void start(Operation operation, const std::string &file, const std::string &colmap_project = {});
};

} // namespace viewer
