#include "capture.h"

#include <engine/gaussian_splat_data.h>
#include <cmath>
#include <iostream>

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " #condition "\n"; return 1; \
} } while (false)

int main(int argc, char **argv) {
    CHECK(argc == 3);
    const auto data = hg::ReadGaussianSplatDataFromFile(argv[1]);
    CHECK(data.ok);
    CHECK(data.data.count == 113648 && data.data.source_count == data.data.count && data.data.sh_degree == 0);
    CHECK(!hg::ReadGaussianSplatDataFromFile(argv[2]).ok);
    CHECK(viewer::format_count(0) == "0");
    CHECK(viewer::format_count(1307339) == "1,307,339");

    std::unique_ptr<viewer::Capture> active;
    std::string error;
    CHECK(viewer::open_capture(active, argv[1], 1.5f, error));
    CHECK(active->count == data.data.count && active->source_count == active->count);
    CHECK(active->file_bytes > 0 && active->splat.IsValid());
    const auto *first = active.get();
    CHECK(!viewer::open_capture(active, argv[2], 1.f, error));
    CHECK(!error.empty() && active.get() == first);
    CHECK(!viewer::open_capture(active, "unsupported.ply", 1.f, error));
    CHECK(!error.empty() && active.get() == first);
    CHECK(!viewer::open_capture(active, "missing-file.hgs", 1.f, error));
    CHECK(!error.empty() && active.get() == first);

    auto &camera = active->camera;
    auto &orbit = camera.orbit;
    const float distance = orbit.distance;
    CHECK(distance > camera.radius && orbit.min_distance > 0.f);
    camera.frame(0.5f, false);
    CHECK(orbit.distance > distance);
    camera.frame(1.5f, true);
    orbit.Update(false, false, 200, 200, 0, 0, 1, 800, 600);
    CHECK(orbit.distance < distance);
    orbit.Update(true, false, 300, 240, 20, 10, 0, 800, 600);
    CHECK(std::abs(orbit.orientation.w) < 1.f);
    orbit.Update(false, true, 300, 240, 20, 10, 0, 800, 600);
    CHECK(orbit.target.x != camera.center.x);
    camera.frame(1.5f, false);
    CHECK(orbit.target.x == camera.center.x && std::abs(orbit.orientation.w) < 1.f);
    camera.frame(1.5f, true);
    CHECK(orbit.distance == distance && orbit.orientation.w == 1.f);
    CHECK(viewer::open_capture(active, argv[1], 1.5f, error));
    CHECK(error.empty() && active->resources.gaussian_splats.GetCount() == 1);
    std::cout << "SDK loaded " << active->count << " splats. Camera and document tests passed.\n";
}
