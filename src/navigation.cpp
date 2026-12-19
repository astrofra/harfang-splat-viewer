#include "navigation.h"

#include <algorithm>
#include <cmath>

namespace viewer {
namespace {

// Saari's orbit and pan use the same velocity filter in different spaces.
hg::Vec3 integrate(hg::Vec3 &velocity, hg::Vec3 displacement, float dt, bool dragging, float limit, float cutoff) {
    if (dragging) {
        constexpr float response = 0.06f;
        auto requested = displacement / dt;
        const float speed = hg::Len(requested);
        if (speed > limit) requested *= limit / speed;
        const float blend = -std::expm1(-dt / response);
        const auto motion = requested * dt + (velocity - requested) * (response * blend);
        velocity += (requested - velocity) * blend;
        return motion;
    }
    if (hg::Len(velocity) < cutoff) {
        velocity = hg::Vec3::Zero;
        return hg::Vec3::Zero;
    }
    constexpr float damping = 5.f;
    const float decay = std::exp(-damping * dt);
    const auto motion = velocity * ((1.f - decay) / damping);
    velocity *= decay;
    return motion;
}

hg::Vec3 rotation_vector(const hg::Quaternion &previous, const hg::Quaternion &current) {
    auto delta = hg::Normalize(hg::Inverse(previous) * current);
    if (delta.w < 0.f) delta *= -1.f; // shortest arc in camera-local space
    const hg::Vec3 axis(delta.x, delta.y, delta.z);
    const float length = hg::Len(axis);
    if (length <= 1e-7f) return hg::Vec3::Zero;
    return axis * (2.f * std::atan2(length, delta.w) / length);
}

} // namespace

void Navigation::stop() {
    angular = linear = hg::Vec3::Zero;
    zooming = false;
    zoom_velocity = 0;
}

void Navigation::reset() {
    stop();
    was_orbiting = was_panning = was_active = false;
}

void Navigation::dolly(hg::TrackballController &camera, float previous, float wheel, float dt) {
    if (!zooming && wheel == 0.f) return;
    const double lo = std::log(double(camera.min_distance)), hi = std::log(double(camera.max_distance));
    const auto clamp = [=](double x) { return std::max(lo, std::min(x, hi)); };
    const double current = clamp(std::log(double(previous)));
    if (!zooming || wheel * zoom_velocity > 0) {
        zoom_target = current;
        zoom_velocity = 0;
    }
    zooming = true;
    zoom_target = clamp(zoom_target - wheel * camera.dolly_speed);

    // Exact critically damped spring in log distance. Reversals abandon pending travel.
    constexpr double frequency = 20;
    const double offset = current - zoom_target, transient = zoom_velocity + frequency * offset;
    const double decay = std::exp(-frequency * dt);
    double position = clamp(zoom_target + (offset + transient * dt) * decay);
    zoom_velocity = (zoom_velocity - frequency * transient * dt) * decay;
    if ((position == lo && zoom_velocity < 0) || (position == hi && zoom_velocity > 0)) zoom_velocity = 0;
    if (std::abs(position - zoom_target) < 1e-5 && std::abs(zoom_velocity) < 1e-4) {
        position = zoom_target;
        zooming = false;
        zoom_velocity = 0;
    }
    camera.distance = std::max(camera.min_distance, std::min(camera.max_distance, float(std::exp(position))));
}

void Navigation::update(hg::TrackballController &camera, const Gesture &input, float dt, bool inertia, float fov) {
    if (input.width <= 0 || input.height <= 0) {
        reset();
        return;
    }
    const bool fresh = !was_active || (input.orbit && !was_orbiting) || (input.pan && !was_panning);
    was_active = true;
    was_orbiting = input.orbit;
    was_panning = input.pan;
    const auto orientation = camera.orientation;
    const auto target = camera.target;
    const float distance = camera.distance;
    camera.Update(!fresh && input.orbit, !fresh && input.pan, input.x, input.y, input.dx, input.dy,
        input.wheel, input.width, input.height, fov);
    // At low frame rates keep the direct input, but discard old momentum.
    if (!inertia || fresh || !(dt > 0.f && dt <= 0.1f)) {
        stop();
        return;
    }

    if (input.pan || input.wheel != 0.f) {
        angular = hg::Vec3::Zero;
    } else {
        const auto rotation = integrate(angular, rotation_vector(orientation, camera.orientation),
            dt, input.orbit, 3.f, 0.005f);
        const float angle = hg::Len(rotation);
        camera.orientation = angle > 1e-8f
            ? hg::Normalize(orientation * hg::QuaternionFromAxisAngle(angle, rotation / angle)) : orientation;
    }
    if (input.pan) {
        zooming = false;
        zoom_velocity = 0;
    } else {
        dolly(camera, distance, input.wheel, dt);
    }
    if (input.orbit || input.wheel != 0.f) {
        linear = hg::Vec3::Zero;
    } else {
        camera.target = target + integrate(linear, camera.target - target, dt, input.pan,
            camera.distance * 3.f, camera.distance * 0.001f);
    }
}

} // namespace viewer
