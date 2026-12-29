// Headless tests of the 3D physics core (physics::PhysicsWorld3D and its
// narrow phase): no window, no ECS, just bodies stepped and checked.
// Run with `ctest --test-dir build` or ./build/engine/physics3d_tests.
#include "physics/Narrowphase3D.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition, ...)                                                   \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(condition)) {                                                     \
            ++g_failures;                                                       \
            std::printf("  FAILED %s:%d: %s\n    ", __FILE__, __LINE__, #condition); \
            std::printf(__VA_ARGS__);                                           \
            std::printf("\n");                                                  \
        }                                                                       \
    } while (0)

using physics::Body3D;
using physics::PhysicsWorld3D;
namespace np = physics::narrowphase;

bool near(float value, float expected, float tolerance)
{
    return std::abs(value - expected) <= tolerance;
}

Body3D ground(std::uint64_t id = 0)
{
    Body3D body;
    body.id = id;
    body.shape = Body3D::Shape::Plane;
    body.type = Body3D::Type::Static;
    return body;
}

Body3D box(std::uint64_t id, glm::vec3 position, glm::vec3 half_extents, float mass = 1.0f)
{
    Body3D body;
    body.id = id;
    body.shape = Body3D::Shape::Box;
    body.half_extents = half_extents;
    body.position = position;
    body.mass = mass;
    return body;
}

Body3D sphere(std::uint64_t id, glm::vec3 position, float radius, float mass = 1.0f)
{
    Body3D body;
    body.id = id;
    body.shape = Body3D::Shape::Sphere;
    body.radius = radius;
    body.position = position;
    body.mass = mass;
    return body;
}

Body3D capsule(std::uint64_t id, glm::vec3 position, float radius, float half_height, glm::quat rotation = {1, 0, 0, 0})
{
    Body3D body;
    body.id = id;
    body.shape = Body3D::Shape::Capsule;
    body.radius = radius;
    body.half_height = half_height;
    body.position = position;
    body.rotation = rotation;
    return body;
}

Body3D &find(PhysicsWorld3D &world, std::uint64_t id)
{
    for (auto &body : world.bodies)
        if (body.id == id)
            return body;
    std::printf("no body %llu\n", static_cast<unsigned long long>(id));
    std::abort();
}

// Steps at a fixed frame rate; `each` runs after every frame.
void run(PhysicsWorld3D &world, float seconds, float frame = 1.0f / 60.0f,
    std::function<void()> const& each = {})
{
    for (float t = 0.0f; t < seconds; t += frame) {
        world.step(frame);
        if (each)
            each();
    }
}

// --- narrow phase ----------------------------------------------------------

void test_sphere_sphere()
{
    np::Manifold m;
    CHECK(!np::sphere_sphere({ {0, 0, 0}, 5 }, { {11, 0, 0}, 5 }, m), "apart spheres touch");
    CHECK(np::sphere_sphere({ {0, 0, 0}, 5 }, { {8, 0, 0}, 5 }, m), "overlapping spheres missed");
    CHECK(near(m.normal.x, 1.0f, 1e-5f) && near(m.points[0].depth, 2.0f, 1e-5f),
        "normal %.3f depth %.3f", m.normal.x, m.points[0].depth);
}

void test_box_box_face()
{
    np::Box a{ {0, 0, 0}, glm::mat3{1.0f}, {10, 10, 10} };
    np::Box b{ {2, 1, 19}, glm::mat3{1.0f}, {10, 10, 10} };
    np::Manifold m;
    CHECK(np::box_box(a, b, m), "stacked boxes missed");
    CHECK(near(m.normal.z, 1.0f, 1e-4f), "normal (%.3f %.3f %.3f)", m.normal.x, m.normal.y, m.normal.z);
    CHECK(m.count == 4, "%d points", m.count);
    for (int i = 0; i < m.count; ++i)
        CHECK(near(m.points[i].depth, 1.0f, 1e-3f), "depth %.4f", m.points[i].depth);

    // Same pair seen from the other side: flipped normal.
    CHECK(np::box_box(b, a, m) && near(m.normal.z, -1.0f, 1e-4f), "reversed normal %.3f", m.normal.z);

    b.center = { 0, 0, 21 };
    CHECK(!np::box_box(a, b, m), "separated boxes touch");

    // A box turned 45 degrees on top: its whole bottom face still rests.
    b.center = { 0, 0, 19 };
    b.axes = glm::mat3_cast(glm::angleAxis(glm::radians(45.0f), glm::vec3{0, 0, 1}));
    CHECK(np::box_box(a, b, m) && m.count == 4 && near(m.normal.z, 1.0f, 1e-4f),
        "rotated face contact: %d points normal z %.3f", m.count, m.normal.z);
}

void test_box_box_edge()
{
    // Two boxes tipped onto an edge each, the edges crossed at a right
    // angle: a single edge-edge contact.
    glm::mat3 const tipped_x = glm::mat3_cast(glm::angleAxis(glm::radians(45.0f), glm::vec3{1, 0, 0}));
    glm::mat3 const tipped_y = glm::mat3_cast(glm::angleAxis(glm::radians(45.0f), glm::vec3{0, 1, 0}));
    float const reach = 10.0f * std::sqrt(2.0f);
    np::Box a{ {0, 0, 0}, tipped_x, {10, 10, 10} };
    np::Box b{ {0, 0, 2 * reach - 1.0f}, tipped_y, {10, 10, 10} };
    np::Manifold m;
    CHECK(np::box_box(a, b, m), "crossed edges missed");
    CHECK(m.count == 1 && near(m.normal.z, 1.0f, 1e-3f) && near(m.points[0].depth, 1.0f, 1e-2f),
        "%d points normal z %.3f depth %.3f", m.count, m.normal.z, m.points[0].depth);
    CHECK(near(m.points[0].position.z, reach - 0.5f, 1e-2f), "point z %.3f", m.points[0].position.z);
}

void test_sphere_box_and_planes()
{
    np::Box b{ {0, 0, 0}, glm::mat3{1.0f}, {10, 10, 10} };
    np::Manifold m;
    CHECK(np::sphere_box({ {0, 0, 14}, 5 }, b, m) && near(m.normal.z, -1.0f, 1e-5f) && near(m.points[0].depth, 1.0f, 1e-4f),
        "sphere on box: normal z %.3f depth %.3f", m.normal.z, m.points[0].depth);
    CHECK(np::sphere_box({ {0, 0, 8}, 5 }, b, m) && near(m.normal.z, -1.0f, 1e-5f) && near(m.points[0].depth, 7.0f, 1e-4f),
        "sphere inside box: normal z %.3f depth %.3f", m.normal.z, m.points[0].depth);

    np::HalfSpace const floor{ {0, 0, 1}, 0.0f };
    CHECK(np::box_half_space({ {0, 0, 9}, glm::mat3{1.0f}, {10, 10, 10} }, floor, m) && m.count == 4
        && near(m.points[0].depth, 1.0f, 1e-4f) && near(m.normal.z, -1.0f, 1e-5f),
        "box on floor: %d points", m.count);
    CHECK(!np::sphere_half_space({ {0, 0, 6}, 5 }, floor, m), "sphere above floor touches");
    CHECK(np::sphere_half_space({ {0, 0, 4}, 5 }, floor, m) && near(m.points[0].depth, 1.0f, 1e-5f),
        "sphere in floor: depth %.3f", m.points[0].depth);
}

void test_capsule_contacts()
{
    np::Capsule const standing{ {0, 0, 0}, {0, 0, 1}, 10, 5 };
    np::Manifold m;
    CHECK(np::sphere_capsule({ {9, 0, 8}, 5 }, standing, m) && near(m.normal.x, -1.0f, 1e-4f) && near(m.points[0].depth, 1.0f, 1e-4f),
        "sphere on its side: normal x %.3f depth %.3f", m.normal.x, m.points[0].depth);
    CHECK(!np::sphere_capsule({ {0, 0, 21}, 5 }, standing, m), "sphere above its tip touches");

    // Crossed, then side by side.
    np::Capsule const across{ {0, 9, 0}, {1, 0, 0}, 10, 5 };
    CHECK(np::capsule_capsule(standing, across, m) && m.count == 1 && near(m.normal.y, 1.0f, 1e-4f)
        && near(m.points[0].depth, 1.0f, 1e-3f), "crossed: %d points depth %.3f", m.count, m.points[0].depth);
    np::Capsule const beside{ {9, 0, 5}, {0, 0, -1}, 10, 5 };
    CHECK(np::capsule_capsule(standing, beside, m) && m.count == 2 && near(m.normal.x, 1.0f, 1e-4f)
        && near(m.points[0].depth, 1.0f, 1e-3f) && near(m.points[0].position.z, -5.0f, 1e-3f)
        && near(m.points[1].position.z, 10.0f, 1e-3f), "side by side: %d points", m.count);
    np::Capsule const through{ {0, 0, 0}, {1, 0, 0}, 10, 5 };
    CHECK(np::capsule_capsule(standing, through, m) && near(std::abs(m.normal.y), 1.0f, 1e-4f)
        && near(m.points[0].depth, 10.0f, 1e-3f), "through each other: depth %.3f", m.points[0].depth);

    np::Box const block{ {0, 0, 0}, glm::mat3{1.0f}, {10, 10, 10} };
    CHECK(np::capsule_box({ {0, 0, 24}, {0, 0, 1}, 10, 5 }, block, m) && m.count == 1 && near(m.normal.z, -1.0f, 1e-4f)
        && near(m.points[0].depth, 1.0f, 1e-3f), "standing on a box: %d points depth %.3f", m.count, m.points[0].depth);
    // Lying across it, longer than it: held at both sides.
    CHECK(np::capsule_box({ {0, 0, 14}, {1, 0, 0}, 30, 5 }, block, m) && m.count == 2 && near(m.normal.z, -1.0f, 1e-4f)
        && near(std::abs(m.points[0].position.x), 10.0f, 1e-3f) && near(m.points[1].depth, 1.0f, 1e-3f),
        "lying on a box: %d points at x %.3f", m.count, m.points[0].position.x);
    // Against the upright edge: pushed out diagonally.
    CHECK(np::capsule_box({ {13, 13, 0}, {0, 0, 1}, 10, 5 }, block, m) && m.count == 1
        && near(m.normal.x, m.normal.y, 1e-4f) && m.normal.x < 0.0f
        && near(m.points[0].depth, 5.0f - 3.0f * std::sqrt(2.0f), 1e-3f), "on an edge: depth %.3f", m.points[0].depth);
    CHECK(!np::capsule_box({ {14, 14, 0}, {0, 0, 1}, 10, 5 }, block, m), "touches past the edge");
    // Its middle inside: out by the nearest face, all the way.
    CHECK(np::capsule_box({ {0, 0, 8}, {1, 0, 0}, 5, 5 }, block, m) && near(m.normal.z, -1.0f, 1e-4f)
        && near(m.points[0].depth, 7.0f, 1e-3f), "inside: normal z %.3f depth %.3f", m.normal.z, m.points[0].depth);
    // Cutting an edge at 45 degrees: out across that edge.
    float const half = std::sqrt(0.5f);
    CHECK(np::capsule_box({ {9, 0, 9}, {half, 0, -half}, 10, 5 }, block, m) && m.count == 1
        && near(m.normal.x, -half, 1e-3f) && near(m.normal.z, -half, 1e-3f)
        && near(m.points[0].depth, 5.0f + std::sqrt(2.0f), 1e-3f),
        "through an edge: normal (%.3f %.3f) depth %.3f", m.normal.x, m.normal.z, m.points[0].depth);

    np::HalfSpace const floor{ {0, 0, 1}, 0.0f };
    CHECK(np::capsule_half_space({ {0, 0, 14}, {0, 0, 1}, 10, 5 }, floor, m) && m.count == 1
        && near(m.points[0].depth, 1.0f, 1e-4f), "standing on the floor: %d points", m.count);
    CHECK(np::capsule_half_space({ {0, 0, 4}, {1, 0, 0}, 10, 5 }, floor, m) && m.count == 2, "lying: %d points", m.count);
}

// Whatever the pose: touching exactly when the closest of many points of
// the segment is near enough, and parted by moving out by the depth.
void test_capsule_box_everywhere()
{
    unsigned seed = 1;
    auto random = [&seed](float from, float to) {
        seed = seed * 1664525u + 1013904223u;
        return from + (to - from) * static_cast<float>(seed >> 8) / 16777216.0f;
    };
    int touching = 0;
    int wrong = 0;
    int still_in = 0;
    for (int i = 0; i < 20000; ++i) {
        auto direction = [&] {
            glm::vec3 v;
            do {
                v = { random(-1, 1), random(-1, 1), random(-1, 1) };
            } while (glm::dot(v, v) < 0.01f);
            return glm::normalize(v);
        };
        np::Box const b{ {0, 0, 0}, glm::mat3_cast(glm::angleAxis(random(0, 6), direction())),
            { random(3, 15), random(3, 15), random(3, 15) } };
        np::Capsule a{ direction() * random(0, 30), direction(), random(0, 15), random(1, 8) };
        float closest = 1.0e9f;
        for (int k = 0; k <= 200; ++k) {
            glm::vec3 const p = glm::transpose(b.axes) * (a.center + a.axis * (a.half_segment * (k / 100.0f - 1.0f)));
            closest = std::min(closest, glm::length(p - glm::clamp(p, -b.half_extents, b.half_extents)));
        }
        np::Manifold m;
        bool const touch = np::capsule_box(a, b, m);
        if (std::abs(closest - a.radius) > 0.02f && touch != (closest < a.radius))
            ++wrong;
        if (!touch)
            continue;
        ++touching;
        float depth = 0.0f;
        for (int k = 0; k < m.count; ++k)
            depth = std::max(depth, m.points[k].depth);
        a.center -= m.normal * (depth + 0.05f);
        still_in += np::capsule_box(a, b, m);
    }
    CHECK(touching > 2000, "only %d touching", touching);
    CHECK(wrong == 0, "%d wrong answers", wrong);
    CHECK(still_in == 0, "%d of %d not parted by their depth", still_in, touching);
}

// --- dynamics --------------------------------------------------------------

void test_drop_and_rest()
{
    PhysicsWorld3D world;
    world.bodies = { ground(), box(1, {0, 0, 200}, {10, 10, 10}) };
    int landings = 0;
    run(world, 3.0f, 1.0f / 60.0f, [&] {
        for (auto id : world.landed())
            landings += id == 1;
    });
    Body3D const& b = find(world, 1);
    CHECK(near(b.position.z, 10.0f, 0.6f), "rest height %.3f", b.position.z);
    CHECK(near(b.position.x, 0.0f, 0.01f) && near(b.position.y, 0.0f, 0.01f), "drifted to (%.3f %.3f)", b.position.x, b.position.y);
    CHECK(b.asleep && b.grounded, "asleep %d grounded %d", b.asleep, b.grounded);
    CHECK(landings == 1, "%d landings", landings);
    glm::vec3 const up = glm::mat3_cast(b.rotation)[2];
    CHECK(near(up.z, 1.0f, 1e-3f), "tilted: up z %.4f", up.z);
}

void test_frame_rate_independence()
{
    auto fall = [](float frame) {
        PhysicsWorld3D world;
        world.bodies = { sphere(1, {0, 0, 1000}, 5) };
        world.bodies[0].linear_damping = 0.0f;
        run(world, 0.5f, frame);
        return find(world, 1).position.z;
    };
    float const slow = fall(1.0f / 30.0f);
    float const fast = fall(1.0f / 144.0f);
    // Free fall: 1000 - 980 * 0.5^2 / 2 = 877.5.
    CHECK(near(slow, 877.5f, 5.0f) && near(fast, 877.5f, 5.0f), "30 fps %.2f, 144 fps %.2f", slow, fast);
}

void test_bounce()
{
    PhysicsWorld3D world;
    world.bodies = { ground(), sphere(1, {0, 0, 300}, 10) };
    world.bodies[1].restitution = 0.8f;
    world.bodies[1].linear_damping = 0.0f;
    float highest_after_bounce = 0.0f;
    bool bounced = false;
    run(world, 2.0f, 1.0f / 60.0f, [&] {
        Body3D const& b = find(world, 1);
        bounced = bounced || b.linear_velocity.z > 0.0f;
        if (bounced)
            highest_after_bounce = std::max(highest_after_bounce, b.position.z);
    });
    // 0.8^2 of the 290 fall = ~186 above the rest height.
    CHECK(bounced && highest_after_bounce > 150.0f && highest_after_bounce < 250.0f,
        "bounced %d up to %.1f", bounced, highest_after_bounce);
}

void test_stack()
{
    PhysicsWorld3D world;
    world.bodies = { ground() };
    constexpr int kHeight = 6;
    for (int i = 0; i < kHeight; ++i)
        world.bodies.push_back(box(static_cast<std::uint64_t>(i + 1), {0, 0, 15.0f + 30.5f * i}, {15, 15, 15}));
    run(world, 6.0f);
    for (int i = 0; i < kHeight; ++i) {
        Body3D const& b = find(world, static_cast<std::uint64_t>(i + 1));
        CHECK(near(b.position.x, 0.0f, 1.0f) && near(b.position.y, 0.0f, 1.0f),
            "box %d slid to (%.2f %.2f)", i, b.position.x, b.position.y);
        CHECK(near(b.position.z, 15.0f + 30.0f * i, 0.6f * (i + 1)), "box %d at z %.2f", i, b.position.z);
        CHECK(b.asleep, "box %d still awake (v %.3f)", i, glm::length(b.linear_velocity));
    }
}

void test_friction()
{
    auto slide = [](float friction) {
        PhysicsWorld3D world;
        world.bodies = { ground(), box(1, {0, 0, 10}, {10, 10, 10}) };
        world.bodies[0].friction = friction;
        world.bodies[1].friction = friction;
        world.bodies[1].linear_damping = 0.0f;
        world.bodies[1].linear_velocity = { 300, 0, 0 };
        run(world, 2.0f);
        return find(world, 1);
    };
    // Stopping distance v^2 / (2 * mu * g) = 300^2 / (2 * 0.5 * 980).
    Body3D const rough = slide(0.5f);
    CHECK(near(rough.position.x, 91.8f, 14.0f), "slid %.1f", rough.position.x);
    CHECK(glm::length(rough.linear_velocity) < 1.0f, "still moving at %.2f", glm::length(rough.linear_velocity));
    glm::vec3 const up = glm::mat3_cast(rough.rotation)[2];
    CHECK(near(up.z, 1.0f, 1e-2f), "tipped over while sliding: up z %.3f", up.z);

    Body3D const ice = slide(0.0f);
    CHECK(near(ice.linear_velocity.x, 300.0f, 1.0f), "ice slowed to %.2f", ice.linear_velocity.x);
}

void test_tumble_flat()
{
    PhysicsWorld3D world;
    world.bodies = { ground(), box(1, {0, 0, 60}, {20, 10, 5}) };
    world.bodies[1].rotation = glm::angleAxis(glm::radians(35.0f), glm::normalize(glm::vec3{1, 0.4f, 0}));
    run(world, 5.0f);
    Body3D const& b = find(world, 1);
    glm::mat3 const axes = glm::mat3_cast(b.rotation);
    // Settled on its broadest face: local Z points straight up or down.
    CHECK(near(std::abs(axes[2].z), 1.0f, 0.02f), "not flat: local z axis z %.3f", axes[2].z);
    CHECK(near(b.position.z, 5.0f, 0.6f), "rests at %.2f", b.position.z);
    CHECK(b.asleep, "still awake");
}

void test_sphere_rolls_on_slope()
{
    // A ramp: a static box tilted 20 degrees about Y, descending toward +x.
    PhysicsWorld3D world;
    Body3D ramp = box(1, {0, 0, 0}, {200, 50, 5});
    ramp.type = Body3D::Type::Static;
    ramp.rotation = glm::angleAxis(glm::radians(20.0f), glm::vec3{0, 1, 0});
    world.bodies = { ramp, sphere(2, {-120, 0, 60}, 8) };
    world.bodies[1].friction = 0.8f;
    run(world, 0.6f);
    Body3D const& ball = find(world, 2);
    CHECK(ball.position.x > -100.0f, "didn't roll down: x %.1f", ball.position.x);
    // Rolling, not sliding: turning about +Y while heading +x.
    CHECK(ball.angular_velocity.y > 1.0f, "not spinning: w.y %.3f", ball.angular_velocity.y);
}

void test_kinematic_push_and_lock_rotation()
{
    PhysicsWorld3D world;
    Body3D pusher = box(1, {-40, 0, 10}, {10, 10, 10});
    pusher.type = Body3D::Type::Kinematic;
    pusher.linear_velocity = { 100, 0, 0 };
    Body3D crate = box(2, {0, 5, 10}, {10, 10, 10});
    crate.lock_rotation = true;
    world.bodies = { ground(), pusher, crate };
    run(world, 2.0f);
    Body3D const& k = find(world, 1);
    Body3D const& c = find(world, 2);
    CHECK(near(k.position.x, 160.0f, 2.0f), "kinematic moved to %.1f", k.position.x);
    CHECK(c.position.x > k.position.x + 15.0f, "crate at %.1f not pushed ahead of %.1f", c.position.x, k.position.x);
    CHECK(near(glm::angle(c.rotation), 0.0f, 1e-4f), "locked crate rotated %.4f", glm::angle(c.rotation));
}

void test_trigger()
{
    PhysicsWorld3D world;
    Body3D zone = sphere(1, {0, 0, 10}, 20);
    zone.is_trigger = true;
    zone.type = Body3D::Type::Kinematic;
    world.bodies = { ground(), zone, box(2, {5, 0, 10}, {10, 10, 10}) };
    run(world, 0.5f);
    bool reported = false;
    for (auto const& c : world.contacts())
        reported = reported || (c.trigger && ((c.id_a == 1 && c.id_b == 2) || (c.id_a == 2 && c.id_b == 1)));
    CHECK(reported, "trigger contact not reported");
    CHECK(near(find(world, 2).position.x, 5.0f, 0.01f), "trigger pushed the box to %.2f", find(world, 2).position.x);
}

void test_sleep_and_wake()
{
    PhysicsWorld3D world;
    world.bodies = { ground(), box(1, {0, 0, 10}, {10, 10, 10}), box(2, {0, 0, 30}, {10, 10, 10}) };
    run(world, 2.0f);
    CHECK(find(world, 1).asleep && find(world, 2).asleep, "stack didn't sleep");

    // Knocking the top one wakes it.
    find(world, 2).linear_velocity = { 0, 0, 200 };
    world.step(1.0f / 60.0f);
    CHECK(!find(world, 2).asleep, "velocity didn't wake");
    run(world, 2.0f);
    CHECK(find(world, 2).asleep && near(find(world, 2).position.z, 30.0f, 1.2f),
        "top didn't settle back: z %.2f", find(world, 2).position.z);

    // Removing the bottom one: the top one must fall, not hover.
    world.remove_body(static_cast<std::size_t>(&find(world, 1) - world.bodies.data()));
    run(world, 2.0f);
    CHECK(near(find(world, 2).position.z, 10.0f, 0.6f), "top hovers at %.2f", find(world, 2).position.z);
}

void test_many_bodies_settle()
{
    // A 6x6x3 pile of alternating boxes and spheres dropped together.
    PhysicsWorld3D world;
    world.bodies = { ground() };
    std::uint64_t id = 1;
    for (int layer = 0; layer < 3; ++layer)
        for (int x = 0; x < 6; ++x)
            for (int y = 0; y < 6; ++y) {
                glm::vec3 const p{ x * 26.0f, y * 26.0f, 20.0f + layer * 30.0f };
                world.bodies.push_back((x + y + layer) % 2 ? box(id, p, {10, 10, 10}) : sphere(id, p, 10));
                ++id;
            }
    run(world, 10.0f);
    int awake = 0;
    int sunk = 0;
    for (auto const& b : world.bodies) {
        awake += b.is_dynamic() && !b.asleep;
        sunk += b.is_dynamic() && b.position.z < 9.0f;
    }
    CHECK(awake == 0, "%d bodies still awake", awake);
    CHECK(sunk == 0, "%d bodies sank into the floor", sunk);
}

void test_impulse_at_point()
{
    PhysicsWorld3D world;
    world.bodies = { ground(), box(1, {0, 0, 10}, {10, 10, 10}), box(2, {100, 0, 10}, {10, 10, 10}) };
    run(world, 1.0f);
    CHECK(find(world, 1).asleep, "didn't settle first");

    // Pushed +y at its top edge: slides +y and tips forward (about -x).
    world.apply_impulse(1, {0, 300, 0}, glm::vec3{0, 0, 20});
    // Through its center: slides, no spin.
    world.apply_impulse(2, {0, 300, 0});
    world.apply_impulse(99, {0, 300, 0});
    world.step(1.0f / 60.0f);
    Body3D const& tipped = find(world, 1);
    Body3D const& slid = find(world, 2);
    CHECK(!tipped.asleep && tipped.linear_velocity.y > 0.0f && tipped.angular_velocity.x < -1.0f,
        "tipped: v.y %.2f w.x %.3f", tipped.linear_velocity.y, tipped.angular_velocity.x);
    CHECK(slid.linear_velocity.y > 100.0f && glm::length(slid.angular_velocity) < 0.5f,
        "slid: v.y %.2f |w| %.3f", slid.linear_velocity.y, glm::length(slid.angular_velocity));
}

void test_raycast_and_overlap()
{
    PhysicsWorld3D world;
    Body3D rotated = box(2, {100, 0, 10}, {10, 10, 10});
    rotated.rotation = glm::angleAxis(glm::radians(45.0f), glm::vec3{0, 0, 1});
    world.bodies = { ground(), box(1, {0, 0, 10}, {10, 10, 10}), rotated, sphere(3, {0, 100, 10}, 10) };
    world.step(1.0f / 60.0f);

    auto hit = world.raycast({0, 0, 100}, {0, 0, -1}, 1000.0f);
    CHECK(hit && hit->id == 1 && near(hit->distance, 80.0f, 0.6f) && near(hit->normal.z, 1.0f, 1e-3f),
        "down onto box: id %llu distance %.2f", hit ? static_cast<unsigned long long>(hit->id) : 0ull, hit ? hit->distance : -1.0f);

    hit = world.raycast({50, 0, 10}, {1, 0, 0}, 1000.0f);
    CHECK(hit && hit->id == 2 && near(hit->distance, 50.0f - 10.0f * std::sqrt(2.0f), 0.6f),
        "toward rotated box: distance %.2f", hit ? hit->distance : -1.0f);

    hit = world.raycast({0, 100, 100}, {0, 0, -1}, 1000.0f, 0xFFFFFFFFu, false, 3);
    CHECK(hit && hit->id == 0 && near(hit->point.z, 0.0f, 1e-3f), "ignoring sphere should hit ground");

    CHECK(!world.raycast({500, 500, 100}, {0, 0, 1}, 1000.0f), "ray up hit something");

    auto found = world.overlap_sphere({0, 100, 25}, 6.0f);
    CHECK(found.size() == 1 && found[0] == 3, "overlap found %zu", found.size());
}

void test_capsule_rests()
{
    glm::quat const lying = glm::angleAxis(glm::radians(90.0f), glm::vec3{0, 1, 0});
    PhysicsWorld3D world;
    Body3D character = capsule(1, {0, 0, 100}, 10, 25);
    character.lock_rotation = true;
    Body3D platform = box(4, {600, 0, 20}, {50, 50, 20});
    platform.type = Body3D::Type::Static;
    world.bodies = { ground(), character, capsule(2, {200, 0, 100}, 10, 25, lying),
        capsule(3, {400, 0, 100}, 10, 25, glm::angleAxis(0.3f, glm::vec3{1, 0, 0})), platform,
        capsule(5, {600, 0, 100}, 10, 25, lying) };
    run(world, 8.0f);
    CHECK(near(find(world, 1).position.z, 25.0f, 0.6f) && find(world, 1).grounded, "character at %.2f", find(world, 1).position.z);
    CHECK(near(find(world, 2).position.z, 10.0f, 0.6f), "lying at %.2f", find(world, 2).position.z);
    CHECK(near(find(world, 3).position.z, 10.0f, 0.6f), "leaning, it didn't fall over: %.2f", find(world, 3).position.z);
    CHECK(near(find(world, 5).position.z, 50.0f, 0.6f), "on the platform at %.2f", find(world, 5).position.z);
    for (std::uint64_t id : { 1, 2, 5 })
        CHECK(find(world, id).asleep, "%llu never rests", static_cast<unsigned long long>(id));
}

void test_capsule_raycast_and_overlap()
{
    PhysicsWorld3D world;
    world.bodies = { capsule(1, {0, 0, 50}, 10, 25) };
    auto hit = world.raycast({100, 0, 60}, {-1, 0, 0}, 1000.0f);
    CHECK(hit && near(hit->distance, 90.0f, 1e-3f) && near(hit->normal.x, 1.0f, 1e-3f), "side at %.3f", hit ? hit->distance : -1.0f);
    hit = world.raycast({0, 0, 200}, {0, 0, -1}, 1000.0f);
    CHECK(hit && near(hit->distance, 125.0f, 1e-3f) && near(hit->normal.z, 1.0f, 1e-3f), "top at %.3f", hit ? hit->distance : -1.0f);
    hit = world.raycast({6, 0, 200}, {0, 0, -1}, 1000.0f);
    CHECK(hit && near(hit->point.z, 73.0f, 1e-2f), "round top at z %.3f", hit ? hit->point.z : -1.0f);
    CHECK(!world.raycast({9, 9, 200}, {0, 0, -1}, 1000.0f), "hit beside it");
    hit = world.raycast({0, 0, 50}, {1, 0, 0}, 1000.0f);
    CHECK(hit && hit->distance == 0.0f, "missed from inside");
    CHECK(world.overlap_sphere({14, 0, 60}, 5.0f).size() == 1 && world.overlap_sphere({16, 0, 60}, 5.0f).empty(), "overlap");
}

// A block of 40 x 40 x 20 with a notch of 20 x 20 from its top to its
// bottom, open toward +x: a U seen from above.
std::shared_ptr<physics::Mesh3D const> notched()
{
    std::vector<glm::vec2> const outline = { {-20, -20}, {20, -20}, {20, -10}, {0, -10}, {0, 10}, {20, 10}, {20, 20}, {-20, 20} };
    std::vector<glm::vec3> points;
    for (float const z : { -10.0f, 10.0f })
        for (glm::vec2 const at : outline)
            points.emplace_back(at, z);
    std::vector<physics::Mesh3D::Triangle> triangles;
    for (std::uint32_t i = 0; i < 8; ++i) {
        std::uint32_t const next = (i + 1) % 8;
        triangles.push_back({ i, next, next + 8 });
        triangles.push_back({ i, next + 8, i + 8 });
    }
    // Its top, then its bottom the other way around.
    for (auto const& [a, b, c] : std::vector<physics::Mesh3D::Triangle>{ {0, 1, 2}, {0, 2, 3}, {0, 3, 7}, {3, 4, 7}, {4, 5, 6}, {4, 6, 7} }) {
        triangles.push_back({ a + 8, b + 8, c + 8 });
        triangles.push_back({ a, c, b });
    }
    return physics::make_mesh(points, triangles);
}

void test_mesh()
{
    CHECK(!physics::make_mesh({}, {}) && !physics::make_mesh({ {0, 0, 0} }, { { 0, 0, 1 } }), "a mesh of nothing");
    PhysicsWorld3D world;
    Body3D hollow;
    hollow.id = 1;
    hollow.shape = Body3D::Shape::Mesh;
    hollow.type = Body3D::Type::Static;
    hollow.mesh = notched();
    hollow.half_extents = hollow.mesh->half_extents();
    hollow.position = { 100, 0, 50 };
    // A ball that rests in what is solid: only rays see a mesh.
    Body3D ball = sphere(2, { 90, 0, 50 }, 5);
    ball.gravity_scale = 0.0f;
    ball.channels = 2;
    hollow.channels = 3;
    world.bodies = { hollow, ball };
    world.step(1.0f / 60.0f);
    CHECK(world.contacts().empty() && near(find(world, 2).position.x, 90.0f, 1e-3f), "a mesh pushes");

    // Down the notch: through. On its arms, and at its end: hit.
    CHECK(!world.raycast({110, 0, 200}, {0, 0, -1}, 1000.0f, 1), "the hollow stops a ray");
    auto hit = world.raycast({110, 15, 200}, {0, 0, -1}, 1000.0f, 1);
    CHECK(hit && near(hit->distance, 140.0f, 1e-3f) && near(hit->normal.z, 1.0f, 1e-3f), "arm at %.3f", hit ? hit->distance : -1.0f);
    hit = world.raycast({200, 0, 50}, {-1, 0, 0}, 1000.0f, 1);
    CHECK(hit && near(hit->distance, 100.0f, 1e-3f) && near(hit->normal.x, 1.0f, 1e-3f), "end of the notch at %.3f", hit ? hit->distance : -1.0f);
    // From inside the notch, then from inside the block.
    hit = world.raycast({110, 0, 50}, {0, 1, 0}, 1000.0f, 1);
    CHECK(hit && near(hit->distance, 10.0f, 1e-3f) && near(hit->normal.y, -1.0f, 1e-3f), "side of the notch at %.3f", hit ? hit->distance : -1.0f);
    hit = world.raycast({90, 0, 50}, {0, 1, 0}, 1000.0f, 1);
    CHECK(hit && hit->distance == 0.0f, "missed from inside");
    // Turned a quarter, the notch looks along +y.
    world.bodies[0].rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3{0, 0, 1});
    hit = world.raycast({100, 100, 50}, {0, -1, 0}, 1000.0f, 1);
    CHECK(hit && near(hit->distance, 100.0f, 1e-3f) && near(hit->normal.y, 1.0f, 1e-3f), "turned, at %.3f", hit ? hit->distance : -1.0f);
}

// --- broad phase: cached grid of resting bodies ----------------------------

void test_moving_wakes_resting_pile()
{
    // A settled pile is all in the resting grid; a ball rolled into it must
    // still be found through it, and knock the bottom crate.
    PhysicsWorld3D world;
    world.bodies = { ground(), box(1, {0, 0, 10}, {10, 10, 10}), box(2, {0, 0, 30}, {10, 10, 10}) };
    run(world, 2.0f);
    CHECK(find(world, 1).asleep && find(world, 2).asleep, "pile didn't sleep");

    Body3D ball = sphere(3, {-200, 0, 8}, 8, 20.0f);
    ball.linear_velocity = { 400, 0, 0 };
    ball.can_sleep = false;
    world.bodies.push_back(ball);
    run(world, 1.0f);
    CHECK(find(world, 3).position.x < 0.0f || !near(find(world, 1).position.x, 0.0f, 1.0f),
        "ball went through the pile: ball x %.1f, crate x %.1f", find(world, 3).position.x, find(world, 1).position.x);
    CHECK(find(world, 1).position.x > 1.0f, "bottom crate not pushed: x %.2f", find(world, 1).position.x);
}

void test_static_body_moved_by_game()
{
    // A static block teleported under a falling ball: the cached grid must
    // notice the move, or the ball would fall through to the floor.
    PhysicsWorld3D world;
    world.bodies = { ground(), box(1, {500, 0, 50}, {30, 30, 50}), sphere(2, {0, 0, 400}, 10) };
    world.bodies[1].type = Body3D::Type::Static;
    world.step(1.0f / 60.0f);
    find(world, 1).position = { 0, 0, 50 };
    run(world, 2.0f);
    CHECK(near(find(world, 2).position.z, 110.0f, 1.5f), "ball at z %.2f, expected on the block (110)", find(world, 2).position.z);
}

void test_resting_grid_kept()
{
    // Once everything sleeps, steps reuse the cached grid.
    PhysicsWorld3D world;
    world.bodies = { ground() };
    for (int i = 0; i < 20; ++i)
        world.bodies.push_back(box(static_cast<std::uint64_t>(i + 1), {i * 40.0f, 0, 10}, {10, 10, 10}));
    run(world, 2.0f);
    int rebuilds = 0;
    run(world, 1.0f, 1.0f / 60.0f, [&]() { rebuilds += world.stats.resting_rebuilds; });
    CHECK(world.stats.awake == 0, "%zu bodies awake", world.stats.awake);
    CHECK(rebuilds == 0, "%d rebuilds while nothing moved", rebuilds);
}

void test_support_removed()
{
    // A pile of three on a block, and a box far away: the block goes, the
    // pile comes down, the other one sleeps on.
    PhysicsWorld3D world;
    world.bodies = { ground() };
    Body3D block = box(1, {0, 0, 25}, {20, 20, 25});
    block.type = Body3D::Type::Static;
    world.bodies.push_back(block);
    for (int i = 0; i < 3; ++i)
        world.bodies.push_back(box(static_cast<std::uint64_t>(i + 2), {0, 0, 60 + i * 20.0f}, {10, 10, 10}));
    world.bodies.push_back(box(9, {500, 0, 10}, {10, 10, 10}));
    run(world, 3.0f);
    CHECK(world.stats.awake == 0, "%zu bodies awake", world.stats.awake);
    for (std::size_t i = 0; i < world.bodies.size(); ++i)
        if (world.bodies[i].id == 1) {
            world.remove_body(i);
            break;
        }
    run(world, 0.1f);
    CHECK(!find(world, 2).asleep && find(world, 9).asleep, "the wrong ones wake");
    run(world, 2.0f);
    for (std::uint64_t id : { 2, 3, 4 })
        CHECK(near(find(world, id).position.z, 10.0f + static_cast<float>(id - 2) * 20.0f, 1.5f), "box at z %.2f", find(world, id).position.z);
}

void test_restless_bodies()
{
    // Static ones the game moves at every step: no rebuild for them, and
    // they're still met.
    PhysicsWorld3D world;
    world.bodies = { ground() };
    for (int i = 0; i < 20; ++i)
        world.bodies.push_back(box(static_cast<std::uint64_t>(i + 1), {i * 40.0f, 0, 10}, {10, 10, 10}));
    run(world, 2.0f);
    for (std::uint64_t id : { 50, 51 }) {
        Body3D moved = box(id, {0, 300, 50}, {10, 10, 10});
        moved.type = Body3D::Type::Static;
        moved.restless = true;
        moved.channels = id == 50 ? 0xFFFFFFFFu : 0u;
        world.bodies.push_back(moved);
    }
    int rebuilds = 0;
    float t = 0.0f;
    run(world, 1.0f, 1.0f / 60.0f, [&]() {
        rebuilds += world.stats.resting_rebuilds;
        t += 0.1f;
        find(world, 50).position.x = find(world, 51).position.x = std::sin(t) * 3.0f;
    });
    CHECK(rebuilds <= 1, "%d rebuilds for what moves apart", rebuilds);

    // A ball falls on it and stays there.
    Body3D ball = box(60, {0, 300, 90}, {10, 10, 10});
    world.bodies.push_back(ball);
    run(world, 1.0f);
    CHECK(near(find(world, 60).position.z, 70.0f, 1.5f), "at z %.2f, expected on it (70)", find(world, 60).position.z);
    // Raycasts see both.
    auto const hit = world.raycast({ 0, 200, 50 }, { 0, 1, 0 }, 500.0f);
    CHECK(hit && hit->id == 50, "the ray misses it");
}

void test_static_body_kept_moving()
{
    // Nobody said it was restless: the grid is rebuilt when it starts and
    // when it has settled, not at every step, and it's met all along.
    PhysicsWorld3D world;
    world.bodies = { ground() };
    for (int i = 0; i < 20; ++i)
        world.bodies.push_back(box(static_cast<std::uint64_t>(i + 1), {i * 40.0f, 0, 10}, {10, 10, 10}));
    Body3D moved = box(50, {0, 300, 50}, {30, 30, 10});
    moved.type = Body3D::Type::Static;
    world.bodies.push_back(moved);
    run(world, 2.0f);
    int rebuilds = 0;
    auto const count = [&]() { rebuilds += world.stats.resting_rebuilds; };
    float t = 0.0f;
    run(world, 2.0f, 1.0f / 60.0f, [&]() {
        count();
        t += 0.1f;
        find(world, 50).position.x = std::sin(t) * 3.0f;
    });
    CHECK(rebuilds <= 2, "%d rebuilds for one that keeps moving", rebuilds);

    world.bodies.push_back(box(60, {0, 300, 90}, {10, 10, 10}));
    run(world, 1.0f);
    CHECK(near(find(world, 60).position.z, 70.0f, 1.5f), "at z %.2f, expected on it (70)", find(world, 60).position.z);

    run(world, world.settings.settle_time);
    CHECK(!find(world, 50).unsettled, "still taken for a moving one");
    rebuilds = 0;
    run(world, 1.0f, 1.0f / 60.0f, count);
    CHECK(rebuilds == 0, "%d rebuilds while nothing moved", rebuilds);
    CHECK(near(find(world, 60).position.z, 70.0f, 1.5f), "at z %.2f, once settled (70)", find(world, 60).position.z);
}

void test_oversized_static_platform()
{
    // A platform far bigger than the grid's cells (sized after the small
    // balls) skips the grid; balls must still land on it.
    PhysicsWorld3D world;
    Body3D platform = box(1, {0, 0, 100}, {2000, 2000, 10});
    platform.type = Body3D::Type::Static;
    world.bodies = { ground(), platform };
    for (int i = 0; i < 5; ++i)
        world.bodies.push_back(sphere(static_cast<std::uint64_t>(i + 2), {i * 300.0f - 600.0f, 0, 300}, 5));
    run(world, 2.0f);
    for (int i = 0; i < 5; ++i) {
        float const z = find(world, static_cast<std::uint64_t>(i + 2)).position.z;
        CHECK(near(z, 115.0f, 1.0f), "ball %d at z %.2f, expected on the platform (115)", i, z);
    }
}

}

void test_squeezed()
{
    // Three that don't give way squeeze one from all sides, then one of them slides
    // along it: it isn't shot off by all they pushed meanwhile.
    PhysicsWorld3D world;
    Body3D one = capsule(1, {0, 0, 90}, 30, 90);
    one.mass = 10.0f;
    one.friction = 0.0f;
    one.lock_rotation = true;
    world.bodies = { ground(), one };
    std::array<glm::vec3, 3> const around{ glm::vec3{-36, 40, 90}, {57, 10, 36}, {0, -59, 36} };
    for (std::size_t i = 0; i < around.size(); ++i) {
        Body3D other = capsule(10 + i, around[i], 30, around[i].z);
        other.type = Body3D::Type::Static;
        world.bodies.push_back(other);
    }
    float fastest = 0.0f;
    // It holds its place, as a player who stands still.
    auto const hold = [&] {
        glm::vec3& velocity = find(world, 1).linear_velocity;
        fastest = std::max(fastest, glm::length(velocity));
        velocity = { 0.0f, 0.0f, velocity.z };
    };
    // They keep coming at it; the first one goes round it meanwhile.
    float aside = 0.0f;
    auto const press = [&] {
        hold();
        for (std::size_t i = 0; i < around.size(); ++i)
            find(world, 10 + i).position = glm::vec3(glm::vec2(find(world, 1).position) + glm::vec2(around[i]) + glm::vec2(i == 0 ? aside : 0.0f, 0.0f), around[i].z);
    };
    run(world, 5.0f, 1.0f / 60.0f, press);
    run(world, 2.0f, 1.0f / 60.0f, [&] {
        aside = std::min(aside + 1.0f, 72.0f);
        press();
    });
    find(world, 11).position.x += 1000.0f;
    run(world, 1.0f, 1.0f / 60.0f, hold);
    // No more than what each of them pushes, and the ground.
    CHECK(fastest < static_cast<float>(around.size() + 1) * world.settings.max_correction_speed, "shot off at %.0f", fastest);
}

int main()
{
    struct Test {
        char const* name;
        void (*run)();
    };
    Test const tests[] = {
        { "sphere/sphere contact", test_sphere_sphere },
        { "box/box face contact", test_box_box_face },
        { "box/box edge contact", test_box_box_edge },
        { "sphere/box and plane contacts", test_sphere_box_and_planes },
        { "capsule contacts", test_capsule_contacts },
        { "capsule/box, any pose", test_capsule_box_everywhere },
        { "drop and rest", test_drop_and_rest },
        { "capsules rest", test_capsule_rests },
        { "capsule raycast and overlap", test_capsule_raycast_and_overlap },
        { "mesh raycast", test_mesh },
        { "frame rate independence", test_frame_rate_independence },
        { "bounce", test_bounce },
        { "stack of boxes", test_stack },
        { "friction", test_friction },
        { "tumbling box lands flat", test_tumble_flat },
        { "sphere rolls down a slope", test_sphere_rolls_on_slope },
        { "kinematic push, locked rotation", test_kinematic_push_and_lock_rotation },
        { "trigger", test_trigger },
        { "sleep and wake", test_sleep_and_wake },
        { "108 bodies settle", test_many_bodies_settle },
        { "impulse at a point", test_impulse_at_point },
        { "raycast and overlap", test_raycast_and_overlap },
        { "moving body wakes a resting pile", test_moving_wakes_resting_pile },
        { "static body moved by the game", test_static_body_moved_by_game },
        { "resting grid kept while still", test_resting_grid_kept },
        { "restless bodies", test_restless_bodies },
        { "static body the game keeps moving", test_static_body_kept_moving },
        { "support removed", test_support_removed },
        { "oversized static platform", test_oversized_static_platform },
        { "squeezed", test_squeezed },
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
