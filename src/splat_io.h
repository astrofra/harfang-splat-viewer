#pragma once

#include <engine/gaussian_splat_data.h>
#include <atomic>

namespace viewer {

hg::GaussianSplatData read_splats(const std::string &path);
void write_hgs(const hg::GaussianSplatData &data, const std::string &path, bool quantized);
void write_ply(const hg::GaussianSplatData &data, const std::string &path, const std::atomic<bool> &canceled);
void select_splats(hg::GaussianSplatData &data, uint32_t count, uint32_t degree);

} // namespace viewer
