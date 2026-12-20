#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace viewer {

// Both streams share a pipe. The caller drains it on the worker, independently of the render loop.
int64_t trainer_process(const std::string &exe, const std::vector<std::string> &args,
    const std::string &cwd, const std::atomic<bool> &cancel, int timeout_seconds,
    const std::function<void(const char *, size_t)> &receive);

} // namespace viewer
