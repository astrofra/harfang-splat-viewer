#pragma once

#include "opensplat.h"
#include <json.hpp>

namespace viewer {

int train_cli(const std::vector<std::string> &args, const std::string &assets, const std::string &reducer);

namespace generation {
using Json = nlohmann::json;

struct Background {
    double radius = 0;
    int count = 16384, views = 96;
    float opacity = .95f;
    std::array<double, 3> center{};
    bool custom_center = false;
};

struct Quality {
    std::string split = "auto";
    int views = 30, width = 0, height = 0, max_blank = 0;
    double min_psnr = 0, min_ssim = -1;
};

void check_quality(Quality &quality, const ProjectInfo &info);
float minimum_radius(const ProjectInfo &info, const std::array<double, 3> &center);
void check_radius(Background &bg, const ProjectInfo &info, const ProjectInfo &validation);
Json materialize(const Background &bg, const ProjectInfo &info, const std::string &input,
    const std::string &output, const std::atomic<bool> &cancel);
Json measure(const Quality &quality, const ProjectInfo &reference, const std::string &input,
    const std::string &output, const std::string &assets, const std::atomic<bool> &cancel);

} // namespace generation
} // namespace viewer
