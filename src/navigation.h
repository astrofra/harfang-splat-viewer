#pragma once

#include <engine/trackball_controller.h>
#include <platform/input_system.h>

namespace viewer {

// Pointer positions, deltas and viewport size share the same pixel coordinates.
struct Gesture {
    float x, y, dx, dy, wheel, width, height;
    bool orbit, pan;
    hg::Vec3 move = hg::Vec3::Zero;

    void anchor_orbit();
};

hg::Vec3 fly_movement(const hg::KeyboardState &keyboard, bool flip_x);

class Navigation {
public:
    void interrupt();
    void reset();
    void align_view(const hg::TrackballController &camera);
    void toggle_fly(const hg::TrackballController &camera);
    bool flying() const { return fly_mode; }
    float fly_speed() const { return speed; }
    void update(hg::TrackballController &camera, const Gesture &input, float seconds, bool inertia, float fov);

private:
    void stop();
    void dolly(hg::TrackballController &camera, float previous, float wheel, float seconds);
    void fly(hg::TrackballController &camera, const Gesture &input, float seconds, bool look, bool inertia);

    bool fly_mode = false;
    hg::Quaternion heading = hg::Quaternion::Identity;
    float pitch = 0.f, speed = 1.f;
    hg::Vec3 angular = hg::Vec3::Zero, linear = hg::Vec3::Zero;
    double zoom_target = 0, zoom_velocity = 0;
    bool zooming = false;
    bool was_orbiting = false, was_panning = false, was_active = false;
};

} // namespace viewer
