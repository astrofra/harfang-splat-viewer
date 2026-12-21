#include "capture.h"

#include <foundation/projection.h>
#include <cmath>
#include <iostream>

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " #condition "\n"; return 1; \
} } while (false)

namespace {

bool near(float a, float b) { return std::abs(a - b) < 0.00002f; }

hg::Vec3 movement(std::initializer_list<hg::Key> keys, bool flip_x = false) {
    hg::KeyboardState state{};
    for (auto key : keys) state.key.set(key);
    return viewer::fly_movement(state, flip_x);
}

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
    // The guide spans 80% of the shorter viewport dimension.
    auto ring = idle;
    CHECK(near(ring.trackball_radius(), 240.f));
    CHECK(ring.ring_opacity(1.f) == 0.f && orbit.ring_opacity(1.f) > 0.f);
    ring.x = 640.f;
    ring.y = 300.f;
    const float rim = ring.ring_opacity(1.f);
    ring.x += 20.f;
    CHECK(rim > ring.ring_opacity(1.f) && ring.ring_opacity(1.f) > 0.f);
    ring.x -= 40.f;
    CHECK(near(ring.ring_opacity(1.f), rim / 2));
    ring.pan = true;
    CHECK(ring.ring_opacity(2.f) == 0.f);
    ring = {200, 240, 0, 0, 0, 400, 800, false, false};
    CHECK(near(ring.trackball_radius(), 160.f) && near(ring.ring_opacity(1.f), rim));

    // A drag through the center subtends twice the half-chord angle.
    auto centered = orbit;
    centered.x = 400.f;
    centered.y = 300.f;
    centered.dx = 24.f;
    centered.dy = 0.f;
    centered.anchor_orbit();
    Fixture sphere;
    sphere.step(centered, 2, false);
    CHECK(near(sphere.camera.orientation.y, 12.f / 240.f));
    CHECK(near(sphere.camera.distance, 3.f) && sphere.camera.target == hg::Vec3::Zero);

    // At the center of the viewport, the front of the subject follows the
    // screen drag. Check both orbit axes and pan in each mode.
    for (auto mode : {viewer::OrbitMode::trackball, viewer::OrbitMode::turntable_y, viewer::OrbitMode::turntable_z}) {
        for (bool inertia : {false, true}) {
            for (bool panning : {false, true}) {
                for (float dy : {-6.f, 6.f}) {
                    viewer::Camera view;
                    view.motion.set_orbit(view.orbit, mode);
                    view.frame(800.f / 600.f, true);
                    const auto front = view.orbit.target - hg::Rotate(view.orbit.orientation, hg::Vec3::Front) * .5f;
                    viewer::Gesture drag{400, 300, 0, dy, 0, 800, 600, !panning, panning};
                    drag.map_from_screen(false, false);
                    if (!panning && mode == viewer::OrbitMode::trackball) drag.anchor_orbit();
                    for (int i = 0; i < 4; ++i)
                        view.motion.update(view.orbit, drag, 1.f / 60.f, inertia, view.fov);
                    const auto eye = hg::GetT(view.orbit.ComputeWorld());
                    const auto local = hg::Rotate(hg::Inverse(view.orbit.orientation), front - eye);
                    CHECK(local.y * dy < 0.f && near(local.x, 0.f));
                }
            }
        }
    }

    // Dragging right along the top edge rolls the subject clockwise.
    viewer::Gesture rim_drag{400, 60, 8, 0, 0, 800, 600, true, false};
    rim_drag.map_from_screen(false, false);
    rim_drag.anchor_orbit();
    Fixture roll;
    roll.step(rim_drag, 2, false);
    CHECK(roll.camera.orientation.z > 0.f);
    auto look = orbit;
    look.map_from_screen(true, true);
    CHECK(look.dx == -orbit.dx && look.dy == orbit.dy);

    for (auto mode : {viewer::OrbitMode::turntable_y, viewer::OrbitMode::turntable_z}) {
        const auto up = mode == viewer::OrbitMode::turntable_y ? hg::Vec3::Up : hg::Vec3::Front;
        for (bool inertia : {false, true}) {
            Fixture rig;
            rig.camera.orientation = hg::QuaternionFromAxisAngle(.72f, hg::Vec3::Front) *
                hg::QuaternionFromAxisAngle(.44f, hg::Vec3::Right);
            rig.camera.target = {4, 2, -3};
            const auto eye = hg::GetT(rig.camera.ComputeWorld());
            rig.navigation.set_orbit(rig.camera, mode);
            CHECK(near(hg::Len(hg::GetT(rig.camera.ComputeWorld()) - eye), 0.f));
            const auto pivot = rig.camera.target;
            auto drag = orbit;
            drag.dy = 0;
            rig.step(drag, 30, inertia);
            rig.step(idle, 15, inertia);
            const auto moved = hg::GetT(rig.camera.ComputeWorld());
            CHECK(hg::Len(moved - eye) > .3f);
            CHECK(near(hg::Dot(moved - eye, up), 0.f));
            CHECK(near(hg::Len(moved - pivot), 3.f) && pivot == rig.camera.target);
            drag.dx = 0;
            for (float dy : {-200.f, 200.f}) {
                drag.dy = dy;
                rig.step(drag, 120, inertia);
                rig.step(idle, 5, inertia);
                const auto q = rig.camera.orientation;
                CHECK(near(hg::Len(q), 1.f));
                CHECK(near(hg::Dot(hg::Rotate(q, hg::Vec3::Right), up), 0.f));
                CHECK(hg::Dot(hg::Rotate(q, hg::Vec3::Up), up) > 0.f);
                CHECK(std::abs(hg::Dot(hg::Rotate(q, hg::Vec3::Front), up)) > .99f);
            }
            rig.navigation.toggle_fly(rig.camera);
            rig.camera.orientation = hg::QuaternionFromAxisAngle(.5f, hg::Vec3::Front);
            rig.navigation.toggle_fly(rig.camera);
            CHECK(!rig.navigation.flying() && rig.navigation.orbit_mode() == mode);
            CHECK(near(hg::Dot(hg::Rotate(rig.camera.orientation, hg::Vec3::Right), up), 0.f));
            viewer::Camera reset;
            reset.motion.set_orbit(reset.orbit, mode);
            reset.frame(1.f, true);
            CHECK(near(hg::Dot(hg::Rotate(reset.orbit.orientation, hg::Vec3::Up), up), 1.f));
            const auto pose = rig.camera.orientation;
            rig.navigation.set_orbit(rig.camera, viewer::OrbitMode::trackball);
            CHECK(rig.camera.orientation == pose);
        }
    }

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
            if (interrupt == 0) f.navigation.interrupt(); // focus or UI capture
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

    // A horizontal drag at the rim keeps rotating for several screen widths.
    // Moving back through the same deltas must undo that rotation.
    for (bool inertia : {false, true}) {
        Fixture continuous;
        auto edge = orbit;
        edge.x = edge.width - 1.f;
        edge.y = edge.height * 0.5f;
        edge.dy = 0.f;
        auto forward = edge;
        forward.anchor_orbit();
        continuous.step(forward, 1, inertia);
        for (int i = 0; i < 240; ++i) {
            const auto before = continuous.camera.orientation;
            continuous.step(forward, 1, inertia);
            CHECK(continuous.camera.orientation != before);
        }
        if (!inertia) {
            edge.dx = -edge.dx;
            edge.anchor_orbit();
            continuous.step(edge, 240, false);
            CHECK(near(continuous.camera.orientation.y, 0.f));
        }
    }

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
    CHECK(movement({hg::K_W}) == hg::Vec3::Front && movement({hg::K_Up}) == hg::Vec3::Front);
    CHECK(movement({hg::K_S}) == hg::Vec3::Back && movement({hg::K_Down}) == hg::Vec3::Back);
    CHECK(movement({hg::K_A}) == hg::Vec3::Left && movement({hg::K_Left}) == hg::Vec3::Left);
    CHECK(movement({hg::K_D}) == hg::Vec3::Right && movement({hg::K_Right}) == hg::Vec3::Right);
    CHECK(movement({hg::K_Space}) == hg::Vec3::Up && movement({hg::K_X}) == hg::Vec3::Down);
    CHECK(movement({hg::K_W, hg::K_Up, hg::K_Down, hg::K_A, hg::K_Right}) == hg::Vec3::Zero);
    CHECK(near(hg::Len(movement({hg::K_W, hg::K_Right, hg::K_Space})), 1.f));
    CHECK(near(hg::Len(movement({hg::K_Up, hg::K_LShift})), 4.f));

    // Switching from a coasting orbit keeps the eye fixed and cancels all momentum.
    Fixture flight;
    flight.step(orbit, 4);
    const auto eye = hg::GetT(flight.camera.ComputeWorld());
    const auto initial = flight.camera.orientation;
    flight.navigation.toggle_fly(flight.camera);
    flight.step(idle, 3);
    CHECK(flight.navigation.flying() && flight.camera.orientation == initial);
    flight.step(orbit); // discard the first drag delta
    CHECK(flight.camera.orientation == initial);
    flight.step(orbit, 5, false);
    const auto world = flight.camera.ComputeWorld();
    CHECK(near(hg::Len(hg::GetT(world) - eye), 0.f));
    CHECK(hg::Dot(hg::GetZ(world), hg::Rotate(initial, hg::Vec3::Right)) > 0.f);
    CHECK(hg::Dot(hg::GetZ(world), hg::Rotate(initial, hg::Vec3::Up)) > 0.f);
    flight.step(zoom, 2, false);
    CHECK(near(flight.navigation.fly_speed(), 2.f) && near(flight.camera.distance, 3.f));
    auto travel = idle;
    travel.move = movement({hg::K_W});
    auto faster = flight;
    flight.step(travel, 30, false, 1.f / 30.f);
    faster.step(travel, 120, false, 1.f / 120.f);
    CHECK(near(hg::Len(flight.camera.target - faster.camera.target), 0.f));
    CHECK(near(hg::Len(hg::GetT(flight.camera.ComputeWorld()) - eye - hg::GetZ(world) * 3.f), 0.f));
    const auto end = flight.camera;
    flight.navigation.interrupt();
    flight.step(orbit);
    CHECK(flight.navigation.flying() && flight.camera.orientation == end.orientation);
    flight.step(idle, 10);
    CHECK(flight.camera.target == end.target);
    flight.navigation.toggle_fly(flight.camera);
    flight.step(idle, 10);
    CHECK(!flight.navigation.flying() && flight.camera.target == end.target && flight.camera.orientation == end.orientation);

    // At 30 and 120 Hz, a held key ramps up and release produces the same glide.
    Fixture glide;
    glide.navigation.toggle_fly(glide.camera);
    auto fast_glide = glide;
    glide.step(travel, 1, true, 1.f / 30.f);
    const float first = glide.camera.target.z;
    CHECK(first > 0.f && first < 1.5f / 30.f);
    glide.step(travel, 1, true, 1.f / 30.f);
    CHECK(glide.camera.target.z > first * 2.f);
    glide.step(travel, 28, true, 1.f / 30.f);
    fast_glide.step(travel, 120, true, 1.f / 120.f);
    const float release = glide.camera.target.z;
    CHECK(near(release, fast_glide.camera.target.z) && release < 1.5f);
    glide.step(idle, 6, true, 1.f / 30.f);
    fast_glide.step(idle, 24, true, 1.f / 120.f);
    CHECK(glide.camera.target.z > release && near(glide.camera.target.z, fast_glide.camera.target.z));
    glide.step(idle, 90);
    CHECK(near(glide.camera.target.z, 1.5f));
    const auto rest = glide.camera.target;
    glide.step(idle, 10);
    CHECK(glide.camera.target == rest);

    // A turn eases out at the same eye position and converges to the direct look angle.
    Fixture turn;
    turn.navigation.toggle_fly(turn.camera);
    auto direct_turn = turn;
    turn.step(orbit, 6);
    direct_turn.step(orbit, 6, false);
    const float yaw = turn.camera.orientation.y;
    CHECK(yaw > 0.f && yaw < direct_turn.camera.orientation.y);
    auto fast_turn = turn;
    turn.step(idle, 6, true, 1.f / 30.f);
    fast_turn.step(idle, 24, true, 1.f / 120.f);
    CHECK(turn.camera.orientation.y > yaw && near(turn.camera.orientation.y, fast_turn.camera.orientation.y));
    turn.step(idle, 60);
    CHECK(near(turn.camera.orientation.y, direct_turn.camera.orientation.y));
    CHECK(near(turn.camera.orientation.x, direct_turn.camera.orientation.x));
    CHECK(near(hg::Len(hg::GetT(turn.camera.ComputeWorld()) - hg::Vec3::Back * 3.f), 0.f));

    // Turning during a glide leaves the direction of travel unchanged.
    Fixture moving;
    moving.navigation.toggle_fly(moving.camera);
    moving.step(travel, 20);
    const auto before_turn = hg::GetT(moving.camera.ComputeWorld());
    moving.step(orbit, 4);
    const auto delta = hg::GetT(moving.camera.ComputeWorld()) - before_turn;
    CHECK(near(delta.x, 0.f) && near(delta.y, 0.f) && delta.z > 0.f);
    for (int interrupt = 0; interrupt < 4; ++interrupt) {
        auto f = moving;
        if (interrupt == 0) f.navigation.interrupt();
        if (interrupt == 1) f.step(idle, 1, false);
        if (interrupt == 2) f.step(idle, 1, true, 0.11f);
        if (interrupt == 3) f.navigation.toggle_fly(f.camera);
        f.step(idle, 15);
        CHECK(f.camera.target == moving.camera.target && f.camera.orientation == moving.camera.orientation);
    }

    // COLMAP reverses screen X after a half turn around the optical axis.
    Fixture colmap;
    colmap.camera.orientation = hg::Quaternion(0, 0, 1, 0);
    colmap.navigation.toggle_fly(colmap.camera);
    travel.move = movement({hg::K_D}, true);
    colmap.step(travel, 1, true, 5.f);
    CHECK(near(colmap.camera.target.x, 0.15f)); // capped at 100 ms

    // The clipping range must follow the eye even far beyond the original orbit distance.
    camera.motion.toggle_fly(camera.orbit);
    travel.move = movement({hg::K_Down, hg::K_RShift});
    for (int i = 0; i < 30; ++i) camera.motion.update(camera.orbit, travel, 0.1f, true, camera.fov);
    float znear, zfar;
    hg::ExtractZRangeFromPerspectiveProjectionMatrix(camera.view(1.f).proj, znear, zfar);
    const auto depth = -hg::GetT(camera.orbit.ComputeWorld()).z;
    CHECK(znear < depth - camera.radius && zfar > depth + camera.radius);
    camera.frame(1.f, false);
    CHECK(!camera.motion.flying() && near(camera.orbit.distance, fit));

    // Reset View keeps Fly and its speed, but discards the old turn and glide.
    for (bool inertia : {false, true}) {
        viewer::Camera view;
        view.frame(1.f, true);
        CHECK(!view.motion.flying());
        view.motion.toggle_fly(view.orbit);
        auto step = [&](const viewer::Gesture &input) {
            view.motion.update(view.orbit, input, 1.f / 60.f, inertia, view.fov);
        };
        step(zoom);
        const float speed = view.motion.fly_speed();
        auto moving_turn = orbit;
        moving_turn.move = movement({hg::K_W}); // physical Z on AZERTY
        step(moving_turn);
        step(moving_turn);
        CHECK(view.orbit.orientation != hg::Quaternion::Identity);
        view.frame(1.f, true);
        step(idle);
        CHECK(view.motion.flying() && near(view.motion.fly_speed(), speed));
        CHECK(view.orbit.orientation == hg::Quaternion::Identity && view.orbit.target == view.center);
        auto forward = idle;
        forward.move = movement({hg::K_W});
        step(forward);
        CHECK(view.orbit.target.z > view.center.z && near(view.orbit.target.x, view.center.x));
        step(orbit);
        step(orbit);
        Fixture fresh;
        fresh.navigation.toggle_fly(fresh.camera);
        fresh.step(orbit, 2, inertia);
        CHECK(view.orbit.orientation == fresh.camera.orientation);
    }
    std::cout << "Saari reference trajectory, orbit and flight checks passed.\n";
}
