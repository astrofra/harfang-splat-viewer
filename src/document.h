#pragma once

#include "capture.h"

namespace viewer {

struct Recipe {
    int max_splats = 0, degree = 0;
    bool uniform = false, quantized = true;

    uint32_t target(uint32_t available) const;
    void set_percent(float percent, uint32_t available);
};

enum class Operation { idle, opening, optimizing, exporting };

struct Job;

// Only poll() publishes a new scene, on the render thread.
class Document {
public:
    explicit Document(std::string reducer);
    ~Document();

    void open(const std::string &path);
    void optimize();
    void export_as(const std::string &path);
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
    void start(Operation operation, const std::string &file);
};

} // namespace viewer
