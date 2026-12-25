#include "splat_io.h"

#include <foundation/file.h>
#include <foundation/string.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace viewer {

hg::GaussianSplatData read_splats(const std::string &path) {
    hg::GaussianSplatDataResult result;
    if (hg::ends_with(path, ".hgs", hg::insensitive))
        result = hg::ReadGaussianSplatDataFromFile(path.c_str());
    else if (hg::ends_with(path, ".ply", hg::insensitive))
        result = hg::ImportGaussianSplatPLYFromFile(path.c_str());
    else if (hg::ends_with(path, ".splat", hg::insensitive))
        result = hg::ImportGaussianSplatBinaryFromFile(path.c_str());
    else if (hg::ends_with(path, ".spz", hg::insensitive))
        result = hg::ImportGaussianSplatSPZFromFile(path.c_str());
    else
        throw std::runtime_error("Choose a Gaussian .ply, .splat, .spz or .hgs file.");
    if (!result.ok) throw std::runtime_error(result.message);
    return std::move(result.data);
}

void write_hgs(const hg::GaussianSplatData &data, const std::string &path, bool quantized) {
    hg::GaussianSplatWriteOptions options;
    options.storage = quantized ? hg::GaussianSplatStorage::Quantized : hg::GaussianSplatStorage::Float32;
    std::string error;
    if (!hg::WriteGaussianSplatDataToFile(data, path.c_str(), &error, options))
        throw std::runtime_error("Cannot encode HGS2. " + error);
}

static uint32_t non_dc(uint32_t degree) { return degree * (degree + 2); }

void select_splats(hg::GaussianSplatData &data, uint32_t count, uint32_t degree) {
    if (!count || count > data.count || degree > data.sh_degree)
        throw std::runtime_error("Invalid splat budget or SH degree.");
    if (count == data.count && degree == data.sh_degree) return;

    const size_t from = 4 * non_dc(data.sh_degree), to = 4 * non_dc(degree);
    // Midpoints match the SDK's uniform import policy. Destination rows never overtake the source.
    for (size_t i = 0; i < count; ++i) {
        const size_t src = ((2 * uint64_t(i) + 1) * data.count) / (2 * count);
        float *row = data.base.data() + 16 * i;
        if (i != src) std::memmove(row, data.base.data() + 16 * src, 16 * sizeof(float));
        if (to) std::memmove(data.higher_sh.data() + i * to, data.higher_sh.data() + src * from, to * sizeof(float));
        for (int axis = 0; axis < 3; ++axis) {
            data.bounds_min[axis] = i ? std::min(data.bounds_min[axis], row[axis]) : row[axis];
            data.bounds_max[axis] = i ? std::max(data.bounds_max[axis], row[axis]) : row[axis];
        }
    }
    data.count = count;
    data.sh_degree = degree;
    data.base.resize(count * 16);
    data.higher_sh.resize(count * to);
}

void write_ply(const hg::GaussianSplatData &data, const std::string &path, const std::atomic<bool> &canceled) {
    const auto bands = non_dc(data.sh_degree);
    std::string header = "ply\nformat binary_little_endian 1.0\ncomment postshot.anti_aliasing=";
    header += std::to_string(int(data.antialiased)) + "\nelement vertex " + std::to_string(data.count) + "\n";
    for (const auto name : {"x", "y", "z", "nx", "ny", "nz", "f_dc_0", "f_dc_1", "f_dc_2"})
        header += std::string("property float ") + name + "\n";
    for (uint32_t i = 0; i < 3 * bands; ++i)
        header += "property float f_rest_" + std::to_string(i) + "\n";
    for (const auto name : {"opacity", "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3"})
        header += std::string("property float ") + name + "\n";
    header += "end_header\n";

    hg::ScopedFile file(hg::OpenWrite(path.c_str()));
    if (!file || hg::Write(file, header.data(), header.size()) != header.size())
        throw std::runtime_error("Cannot write the Gaussian PLY header.");
    // Both supported hosts are little-endian. Batch records to avoid per-splat file locks.
    const size_t stride = 17 + 3 * bands, batch = 2048;
    std::vector<float> rows(batch * stride, 0.f);
    for (size_t first = 0; first < data.count && !canceled; first += batch) {
        const size_t n = std::min(batch, data.count - first);
        for (size_t i = 0; i < n; ++i) {
            const size_t index = first + i;
            const auto *base = data.base.data() + 16 * index;
            auto *record = rows.data() + i * stride;
            auto *out = record;
            std::copy_n(base, 3, out);
            // The previous batch's half-turn may have changed the sign of zero.
            std::fill_n(out + 3, 3, 0.f);
            std::copy_n(base + 12, 3, out + 6);
            out += 9;
            for (size_t channel = 0; channel < 3; ++channel)
                for (size_t k = 0; k < bands; ++k)
                    *out++ = data.higher_sh[(index * bands + k) * 4 + channel];
            const double alpha = base[3];
            *out++ = alpha <= 0 ? -80.f : alpha >= 1 ? 80.f : float(std::log(alpha / (1 - alpha)));
            for (int axis = 0; axis < 3; ++axis) *out++ = std::log(base[4 + axis]);
            std::copy_n(base + 8, 4, out);
            if (!hg::ConvertGaussianSplatToPLYFrame(record, stride))
                throw std::runtime_error("Unsupported Gaussian PLY layout.");
        }
        const size_t bytes = n * stride * sizeof(float);
        if (hg::Write(file, rows.data(), bytes) != bytes)
            throw std::runtime_error("Cannot write Gaussian PLY data. Check free disk space.");
    }
}

} // namespace viewer
