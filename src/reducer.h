#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace viewer {

// Runs the standalone tool with input.ply and output.ply in a private directory.
void run_reducer(const std::string &executable, const std::string &directory, uint32_t target,
    uint32_t degree, const std::atomic<bool> &canceled);

} // namespace viewer
