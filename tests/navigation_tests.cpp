#include "capture.h"

#include <cmath>
#include <iostream>

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " #condition "\n"; return 1; \
} } while (false)

namespace {

bool near(float a, float b) { return std::abs(a - b) < 0.00002f; }

const viewer::Gesture idle{420, 310, 0, 0, 0, 800, 600, false, false};
const viewer::Gesture orbit{420, 310, 10, -4, 0, 800, 600, true, false};
const viewer::Gesture pan{420, 310, -12, 6, 0, 800, 600, false, true};
const viewer::Gesture zoom{420, 310, 0, 0, 2, 800, 600, false, false};

struct Fixture {
    hg::TrackballController camera{hg::Vec3::Zero, 3.f};
    viewer::Navigation navigation;

    void step(const viewer::Gesture &input, int count = 1, bool enabled = true, float dt = 1.f / 60.f) {
        for (int i = 0; i < count; ++i)
            navigation.update(camera, input, dt, enabled, viewer::vertical_fov);
    }
};

} // namespace

int main() {
    // Reference samples from the three Saari Lua controllers at 60 Hz. Each
    // drag includes one suppressed button-down frame and five motion frames.
    Fixture s;
    s.step(orbit, 6);
    CHECK(near(s.camera.orientation.y, 0.038272321f));
    s.step(idle, 4);
    CHECK(near(s.camera.orientation.x, 0.032125041f) && near(s.camera.orientation.y, 0.080725446f));
    CHECK(near(s.camera.orientation.z, 0.004845997f) && near(s.camera.orientation.w, 0.996206760f));
    s.step(pan, 6);
    CHECK(near(s.camera.target.x, 0.157460600f));
    s.step(idle, 4);
    CHECK(near(s.camera.target.x, 0.332448125f) && near(s.camera.target.y, -0.162703693f));
    CHECK(near(s.camera.target.z, -0.064839631f) && near(s.camera.orientation.y, 0.080725446f));
    s.step(zoom);
    CHECK(near(s.camera.distance, 2.968041420f));
    s.step(idle, 5);
    CHECK(near(s.camera.distance, 2.601410151f));
    auto reverse = zoom;
    reverse.wheel = -0.5f;
    s.step(reverse);
    CHECK(near(s.camera.distance, 2.608384848f));
    s.step(idle, 5);
    CHECK(near(s.camera.distance, 2.695795536f) && near(s.camera.target.x, 0.332448125f));

    // Identical wall time after release at 30 and 120 Hz.
    for (const auto &gesture : {orbit, pan, zoom}) {
        Fixture slow;
        slow.step(idle);
        slow.step(gesture, 3);
        auto fast = slow;
        slow.step(idle, 12, true, 1.f / 30.f);
        fast.step(idle, 48, true, 1.f / 120.f);
        CHECK(near(slow.camera.orientation.y, fast.camera.orientation.y));
        CHECK(near(slow.camera.target.x, fast.camera.target.x));
        CHECK(near(slow.camera.distance, fast.camera.distance));

        for (int interrupt = 0; interrupt < 3; ++interrupt) {
            Fixture f;
            f.step(idle);
            f.step(gesture, 3);
            const auto pose = f.camera;
            if (interrupt == 0) f.navigation.reset(); // focus or UI capture
            if (interrupt == 1) f.step(idle, 1, false);
            if (interrupt == 2) f.step(idle, 1, true, 0.11f);
            f.step(idle, 10);
            CHECK(near(f.camera.distance, pose.distance) && f.camera.target == pose.target);
            CHECK(f.camera.orientation == pose.orientation);
        }
    }

    Fixture direct;
    auto expected = direct.camera;
    direct.step(orbit, 2, false);
    expected.Update(true, false, 420, 310, 10, -4, 0, 800, 600);
    direct.step(pan, 2, false);
    expected.Update(false, true, 420, 310, -12, 6, 0, 800, 600);
    direct.step(zoom, 1, false);
    expected.Update(false, false, 420, 310, 0, 0, 2, 800, 600);
    direct.step(idle, 10);
    CHECK(direct.camera.orientation == expected.orientation && direct.camera.target == expected.target);
    CHECK(near(direct.camera.distance, expected.distance));
    direct.step(zoom, 1, true, 0.15f);
    CHECK(near(direct.camera.distance, expected.distance * std::exp(-2.f * expected.dolly_speed)));

    auto wheel = zoom;
    for (const float direction : {1000.f, -1000.f}) {
        wheel.wheel = direction;
        s.step(wheel);
        s.step(idle, 120);
        CHECK(near(s.camera.distance, direction > 0 ? s.camera.min_distance : s.camera.max_distance));
    }
    viewer::Camera camera;
    camera.frame(1.f, true);
    camera.motion.update(camera.orbit, idle, 0.02f, true, viewer::vertical_fov);
    camera.motion.update(camera.orbit, zoom, 0.02f, true, viewer::vertical_fov);
    camera.frame(1.f, false);
    const float fit = camera.orbit.distance;
    camera.motion.update(camera.orbit, idle, 0.02f, true, viewer::vertical_fov);
    camera.motion.update(camera.orbit, idle, 0.02f, true, viewer::vertical_fov);
    CHECK(near(camera.orbit.distance, fit));
    std::cout << "Saari reference trajectory and navigation checks passed.\n";
}
