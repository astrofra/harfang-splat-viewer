#pragma once

#include <engine/trackball_controller.h>

namespace viewer {

// Pointer positions, deltas and viewport size share the same pixel coordinates.
struct Gesture {
    float x, y, dx, dy, wheel, width, height;
    bool orbit, pan;
};

class Navigation {
public:
    void reset();
    void update(hg::TrackballController &camera, const Gesture &input, float seconds, bool inertia, float fov);

private:
    void stop();
    void dolly(hg::TrackballController &camera, float previous, float wheel, float seconds);

    hg::Vec3 angular = hg::Vec3::Zero, linear = hg::Vec3::Zero;
    double zoom_target = 0, zoom_velocity = 0;
    bool zooming = false;
    bool was_orbiting = false, was_panning = false, was_active = false;
};

} // namespace viewer
