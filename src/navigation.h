#pragma once

#include <engine/trackball_controller.h>
#include <platform/input_system.h>

namespace viewer {

enum class OrbitMode { trackball, turntable_y, turntable_z };

// Pointer positions, deltas and viewport size share the same pixel coordinates.
struct Gesture {
    float x, y, dx, dy, wheel, width, height;
    bool orbit, pan;
    hg::Vec3 move = hg::Vec3::Zero;

    void map_from_screen(bool flip_x, bool flying);
    void anchor_orbit();
    float trackball_radius() const;
    float ring_opacity(float dpi) const;
};

hg::Vec3 fly_movement(const hg::KeyboardState &keyboard, bool flip_x);

class Navigation {
public:
    void interrupt();
    void reset();
    void align_view(const hg::TrackballController &camera);
    void toggle_fly(hg::TrackballController &camera);
    OrbitMode orbit_mode() const { return mode; }
    void set_orbit(hg::TrackballController &camera, OrbitMode next);
    bool flying() const { return fly_mode; }
    float fly_speed() const { return speed; }
    void update(hg::TrackballController &camera, const Gesture &input, float seconds, bool inertia, float fov);

private:
    OrbitMode mode = OrbitMode::trackball;
    void turntable(hg::TrackballController &camera, float yaw, float pitch_delta);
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
