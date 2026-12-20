#include "navigation.h"

#include <algorithm>
#include <cmath>

namespace viewer {
namespace {

// Integrate the exponential approach to the requested velocity over the whole frame.
hg::Vec3 follow_velocity(hg::Vec3 &velocity, const hg::Vec3 &requested, float dt, float response) {
    const float blend = -std::expm1(-dt / response);
    const auto motion = requested * dt + (velocity - requested) * (response * blend);
    velocity += (requested - velocity) * blend;
    return motion;
}

// Saari's orbit and pan use the same velocity filter in different spaces.
hg::Vec3 integrate(hg::Vec3 &velocity, hg::Vec3 displacement, float dt, bool dragging, float limit, float cutoff) {
    if (dragging) {
        auto requested = displacement / dt;
        const float speed = hg::Len(requested);
        if (speed > limit) requested *= limit / speed;
        return follow_velocity(velocity, requested, dt, 0.06f);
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

void Gesture::anchor_orbit() {
    // Sample each delta around the press point, leaving room inside the
    // arcball. Projecting both ends onto the rim would stall radial drags.
    const float cx = width * 0.5f, cy = height * 0.5f;
    const float ax = x - cx, ay = y - cy;
    const float radius = 0.8f * std::min(cx, cy);
    if (radius <= 0.f) return;
    const float scale = radius / std::max(radius, std::sqrt(ax * ax + ay * ay));
    x = cx + ax * scale + dx * 0.5f;
    y = cy + ay * scale + dy * 0.5f;
}

hg::Vec3 fly_movement(const hg::KeyboardState &keyboard, bool flip_x) {
    // GLFW reports physical positions. The same four keys read ZQSD on AZERTY.
    const auto &key = keyboard.key;
    const float forward = float(key[hg::K_W] || key[hg::K_Up]) - float(key[hg::K_S] || key[hg::K_Down]);
    const float right = float(key[hg::K_D] || key[hg::K_Right]) - float(key[hg::K_A] || key[hg::K_Left]);
    const float up = float(key[hg::K_Space]) - float(key[hg::K_X]);
    const hg::Vec3 direction(flip_x ? -right : right, up, forward);
    const float boost = key[hg::K_LShift] || key[hg::K_RShift] ? 4.f : 1.f;
    return direction * (boost / std::max(1.f, hg::Len(direction)));
}

void Navigation::stop() {
    angular = linear = hg::Vec3::Zero;
    zooming = false;
    zoom_velocity = 0;
}

void Navigation::interrupt() {
    stop();
    was_orbiting = was_panning = was_active = false;
}

void Navigation::reset() {
    interrupt();
    fly_mode = false;
}

void Navigation::align_view(const hg::TrackballController &camera) {
    interrupt();
    // Each capture can have its own up axis, including rolled COLMAP views.
    heading = camera.orientation;
    pitch = 0.f;
}

void Navigation::toggle_fly(const hg::TrackballController &camera) {
    align_view(camera);
    fly_mode = !fly_mode;
    speed = 1.f;
}

void Navigation::fly(hg::TrackballController &camera, const Gesture &input, float dt, bool look, bool inertia) {
    const bool smooth = inertia && dt > 0.f && dt <= 0.1f;
    if (!smooth) stop();

    // Grabbing the view again stops a previous turn without interrupting flight.
    if (input.orbit && !look) angular = hg::Vec3::Zero;
    auto turn = look ? hg::Vec3(input.dx, input.dy, 0.f) * (hg::Pi / input.height) : hg::Vec3::Zero;
    if (smooth) {
        turn = follow_velocity(angular, turn / dt, dt, 0.06f);
        if (hg::Len(angular) < 0.0001f) angular = hg::Vec3::Zero;
    }
    if (turn.x != 0.f || turn.y != 0.f) {
        const float limit = hg::Pi * 0.495f;
        pitch = std::max(-limit, std::min(pitch + turn.y, limit));
        if (std::abs(pitch) == limit) angular.y = 0.f;
        heading = hg::Normalize(heading * hg::QuaternionFromAxisAngle(turn.x, hg::Vec3::Up));
        const auto rotation = hg::Normalize(heading * hg::QuaternionFromAxisAngle(pitch, hg::Vec3::Right));
        // Move the orbit pivot with the look direction so the eye stays fixed.
        camera.target += (hg::Rotate(rotation, hg::Vec3::Front) -
            hg::Rotate(camera.orientation, hg::Vec3::Front)) * camera.distance;
        camera.orientation = rotation;
    }
    if (input.wheel != 0.f)
        speed = std::max(1.f / 64.f, std::min(speed * std::exp2(input.wheel * 0.25f), 16.f));
    if (!(dt > 0.f)) return;

    // World-space momentum keeps a glide on course while the user looks around.
    const float scale = camera.distance * 0.5f * speed;
    const auto requested = hg::Rotate(camera.orientation, input.move) * scale;
    if (smooth) {
        camera.target += follow_velocity(linear, requested, dt, 0.12f);
        if (hg::Len(linear) < scale * 0.0001f) linear = hg::Vec3::Zero;
    } else {
        camera.target += requested * std::min(dt, 0.1f);
    }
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
        interrupt();
        return;
    }
    const bool fresh = !was_active || (input.orbit && !was_orbiting) || (input.pan && !was_panning);
    was_active = true;
    was_orbiting = input.orbit;
    was_panning = input.pan;
    if (fly_mode) {
        fly(camera, input, dt, !fresh && input.orbit, inertia);
        return;
    }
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
