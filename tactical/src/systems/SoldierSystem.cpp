#include "SoldierSystem.hpp"
#include "Controls.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include <algorithm>
#include <optional>

namespace {

// Nothing of the building where the head would be.
bool can_stand(tactical::Building const& building, glm::vec3 feet)
{
    using namespace tactical;
    for (float const x : { -0.7f, 0.0f, 0.7f })
        for (float const y : { -0.7f, 0.0f, 0.7f })
            if (building.trace(feet + glm::vec3(x * kPlayerRadius, y * kPlayerRadius, 90.0f), { 0.0f, 0.0f, 1.0f }, kPlayerHeight - 90.0f))
                return false;
    return true;
}

// What the head keeps from a wall when leaning.
constexpr float kLeanRoom = 18.0f;
constexpr float kClimbTime = 0.6f;
// How far from what is climbed over, from the middle of the body.
constexpr float kClimbReach = 85.0f;
// Crouched, with some room.
constexpr float kClimbBody = 110.0f;
constexpr float kClimbRadius = 27.0f;

// Units a second.
constexpr float kCrouchSpeed = 160.0f;
constexpr float kSlowSpeed = 190.0f;
constexpr float kSpeed = 330.0f;
constexpr float kSprintSpeed = 480.0f;
// Aiming, always: crouched, leaning or as the sight comes up.
constexpr float kAimSpeed = 160.0f;

struct Climb {
    glm::vec3 to;
    float height;
};

// Over what is in front, if it is no higher than a window's sill, no thicker
// than a sofa, and leaves room above and behind.
std::optional<Climb> find_climb(tactical::Building const& building, physics::PhysicsWorld3D const *world, glm::vec3 feet, glm::vec2 forward)
{
    using namespace tactical;
    // Its floor: heights here are from it.
    float const floor = static_cast<float>(building.spot_of(feet).z) * kStoreyHeight;
    std::optional<Building::Hit> hit;
    for (int z = 0; z < kWindowFrom; ++z) {
        auto const low = building.trace({ feet.x, feet.y, floor + (static_cast<float>(z) + 0.5f) * kBlock }, { forward, 0.0f }, kClimbReach);
        if (low && (!hit || low->distance < hit->distance))
            hit = low;
    }
    if (!hit || std::abs(hit->normal.z) > 0.5f || hit->distance <= 0.0f)
        return std::nullopt;
    glm::vec3 const way = -glm::round(hit->normal);
    if (glm::dot(glm::vec2(way), forward) < 0.6f)
        return std::nullopt;
    glm::vec3 const aside(-way.y, way.x, 0.0f);

    // The top of what is under that box, up to the sill.
    auto const top = [&building, floor](glm::vec3 low, glm::vec3 high) {
        for (int z = kWindowFrom - 1; z >= 0; --z) {
            low.z = floor + (static_cast<float>(z) + 0.3f) * kBlock;
            high.z = floor + (static_cast<float>(z) + 0.7f) * kBlock;
            if (!building.empty(low, high))
                return floor + static_cast<float>(z + 1) * kBlock;
        }
        return floor;
    };
    // Straight ahead, or a little to the side to fit in the opening.
    for (float const shift : { 0.0f, 12.0f, -12.0f, 25.0f, -25.0f, 37.0f, -37.0f, 50.0f, -50.0f }) {
        glm::vec3 from = feet + aside * shift;
        from.z = floor;
        float const to_side = glm::dot(hit->point - from, way);
        for (int depth = 1; depth <= 4; ++depth) {
            glm::vec3 to = from + way * (to_side + static_cast<float>(depth) * kBlock + kClimbRadius + 5.0f);
            glm::vec3 const body(kClimbRadius, kClimbRadius, 0.0f);
            glm::vec3 const face = from + way * to_side;
            glm::vec3 const low = glm::min(face, to) - glm::abs(aside) * kClimbRadius;
            glm::vec3 const high = glm::max(face, to) + glm::abs(aside) * kClimbRadius;
            float const over = top(low, high);
            float const landing = top(to - body, to + body);
            if (landing >= over)
                continue;
            if (!building.empty({ low.x, low.y, over + 2.0f }, { high.x, high.y, over + kClimbBody }))
                break;
            to.z = landing;
            // Nor a crate or a robot.
            if (world) {
                glm::vec3 const start = from + glm::vec3(0.0f, 0.0f, over + 40.0f);
                glm::vec3 const end{ to.x, to.y, start.z };
                std::uint32_t const channels = channel::kShot | channel::kHitbox;
                auto const under = world->raycast(end, { 0.0f, 0.0f, -1.0f }, 300.0f, channels, true);
                if (world->raycast(start, way, glm::distance(start, end) + kClimbRadius, channels, true) || (under && under->point.z > landing + 5.0f))
                    break;
            }
            return Climb{ to, over };
        }
    }
    return std::nullopt;
}

}

void SoldierSystem::setup(ecs::SystemSetup& setup)
{
    setup.before<PhysicsSystem3D>();
}

void SoldierSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    using namespace tactical;
    auto locked = sys.resource<Level>().operator->();
    Level& level = *locked.operator->();
    // A client has no building yet.
    if (dt <= 0.0f || level.round == 0)
        return;
    for (auto [entity, soldier, input, body, weapon, stance, transform, collider, health] :
        sys.query<Soldier, input::PlayerInput, physics::RigidBody3D, Weapon, Stance, ecs::Transform, physics::Collider3D, Health>()) {
        health.hurt = std::max(health.hurt - dt / 0.5f, 0.0f);
        move(sys, level, { soldier, input, body, weapon, stance, transform, collider, health.left <= 0.0f }, dt);
        if (entity != level.player)
            continue;
        glm::vec3 const eyes = eyes_of(stance);
        level.ear = transform.get_local_position() + eyes;
        if (auto& view = sys.get<ecs::Transform>(level.view))
            view->set_local_position(eyes);
    }
}

void SoldierSystem::move(Accessor& sys, tactical::Level& level, Body const& self, float dt)
{
    using namespace tactical;
    auto const& [soldier, input, body, weapon, stance, transform, collider, down] = self;
    bool const climbing = stance.climb > 0.0f;
    bool const low = input.held(controls::kCrouch) || down || climbing
        || (stance.crouch > 0.0f && !can_stand(level.building, transform.get_local_position()));
    stance.crouch = std::clamp(stance.crouch + (low ? dt : -dt) / 0.18f, 0.0f, 1.0f);
    collider.half_height = body_height(stance) * 0.5f;
    collider.offset.z = collider.half_height;

    float const yaw = input.axes[controls::kYawAxis];
    glm::vec2 const forward{ std::cos(yaw), std::sin(yaw) };
    glm::vec2 const right{ -forward.y, forward.x };

    // To the side, as far as the walls let it: a press leans, another, or
    // going down, stands back up.
    if (input.just_pressed(controls::kLeanRight))
        stance.leaning = stance.leaning > 0.0f ? 0.0f : 1.0f;
    if (input.just_pressed(controls::kLeanLeft))
        stance.leaning = stance.leaning < 0.0f ? 0.0f : -1.0f;
    if (down)
        stance.leaning = 0.0f;
    float const asked = climbing ? 0.0f : stance.leaning;
    // Fast, then easing in: about a quarter of a second.
    float const turned = dt * (1.0f + 8.0f * std::abs(asked - stance.lean));
    stance.lean += std::clamp(asked - stance.lean, -turned, turned);
    float const reach = lean_reach(stance);
    auto const world = sys.resource<physics::PhysicsWorld3D>();
    if (stance.lean != 0.0f) {
        glm::vec3 const side = glm::vec3(right, 0.0f) * (stance.lean > 0.0f ? 1.0f : -1.0f);
        // Where the head is upright, and as low as it gets. Walls, and a crate
        // or a robot too: the camera never goes into them.
        for (float const height : { eye_height(stance), eyes_of(stance).z }) {
            glm::vec3 const head = transform.get_local_position() + glm::vec3(0.0f, 0.0f, height);
            float distance = reach + kLeanRoom;
            if (auto const wall = level.building.trace(head, side, distance))
                distance = wall->distance;
            if (world.is_valid())
                if (auto const thing = world->raycast(head, side, distance, channel::kShot | channel::kHitbox, true))
                    distance = thing->distance;
            float const aside = std::clamp(distance - kLeanRoom, 0.0f, reach);
            float const most = std::asin(aside / reach * std::sin(kLeanAngle)) / kLeanAngle;
            stance.lean = std::clamp(stance.lean, -most, most);
        }
    }
    stance.leaned = right * (reach * std::sin(stance.lean * kLeanAngle) / std::sin(kLeanAngle));
    stance.ahead = forward;
    stance.pitch = input.axes[controls::kPitchAxis];

    // On stairs, held on the slope they make rather than by the physics: no hop
    // from step to step, no sliding. The same between the beams of a floor. Not when jumping over them.
    std::optional<float> stairs = climbing ? std::nullopt : level.building.footing(transform.get_local_position());
    if (stairs) {
        float const over = transform.get_local_position().z - *stairs;
        if (over > (body.gravity_scale == 0.0f ? 25.0f : 4.0f) || over < -60.0f || body.linear_velocity.z > 250.0f)
            stairs.reset();
    }
    body.gravity_scale = stairs ? 0.0f : 1.0f;
    bool const grounded = body.grounded || stairs;

    // Up, across, down: nothing else moves it meanwhile.
    soldier.can_climb = false;
    collider.channels = climbing ? 0u : channel::kSolid;
    if (climbing) {
        stance.climb = std::max(stance.climb - dt / kClimbTime, 0.0f);
        float const done = 1.0f - stance.climb;
        glm::vec3 position = glm::mix(stance.climb_from, stance.climb_to, glm::smoothstep(0.1f, 1.0f, done));
        position.z = done < 0.5f ? glm::mix(stance.climb_from.z, stance.climb_height, glm::smoothstep(0.0f, 0.35f, done))
                                 : glm::mix(stance.climb_height, stance.climb_to.z, glm::smoothstep(0.8f, 1.0f, done));
        transform.set_local_position(position);
        body.linear_velocity = glm::vec3(0.0f);
        if (stance.climb <= 0.0f)
            collider.channels = channel::kSolid;
        return;
    }
    if (grounded && !stairs && !down) {
        auto const climb = find_climb(level.building, world.is_valid() ? world.operator->().operator->() : nullptr, transform.get_local_position(), forward);
        soldier.can_climb = climb.has_value();
        if (climb && input.just_pressed(controls::kJump)) {
            stance.climb = 1.0f;
            stance.climb_from = transform.get_local_position();
            stance.climb_to = climb->to;
            stance.climb_height = climb->height;
            level.noises.push_back({ transform.get_local_position(), 300.0f });
            return;
        }
    }
    glm::vec2 wanted{ 0.0f };
    if (input.held(controls::kForward)) wanted += forward;
    if (input.held(controls::kBack)) wanted -= forward;
    if (input.held(controls::kRight)) wanted += right;
    if (input.held(controls::kLeft)) wanted -= right;
    if (down)
        wanted = {};
    if (glm::length(wanted) > 0.0f) {
        // Forward only; over the slow walk, which comes back after.
        bool const sprint = asked == 0.0f && input.held(controls::kSprint) && glm::dot(wanted, forward) > 0.5f;
        bool const slow = asked != 0.0f || input.held(controls::kWalk);
        wanted = glm::normalize(wanted) * (input.held(controls::kAim) ? kAimSpeed : low ? kCrouchSpeed : sprint ? kSprintSpeed : slow ? kSlowSpeed : kSpeed);
    }

    // At full speed in about a tenth of a second; hardly steered in the air.
    glm::vec2 const speed{ body.linear_velocity };
    // Sprinting is heard from far, the slow walk isn't.
    if (float const now = glm::length(speed); grounded && !low && now > 260.0f)
        level.noises.push_back({ transform.get_local_position(), now > 400.0f ? 650.0f : 350.0f });
    glm::vec2 const change = wanted - speed;
    float const most = (grounded ? 4000.0f : 600.0f) * dt;
    float const needed = glm::length(change);
    glm::vec2 const now = needed <= most ? wanted : speed + change / needed * most;
    float vertical = body.linear_velocity.z;
    if (stairs) {
        // Where the slope will be after this tick. Slower than a jump, see above.
        glm::vec3 const feet = transform.get_local_position();
        auto const next = level.building.footing(feet + glm::vec3(now * dt, 0.0f));
        vertical = std::clamp((next.value_or(*stairs) - feet.z) / dt, -245.0f, 245.0f);
    }
    if (input.just_pressed(controls::kJump) && grounded && stance.crouch < 0.5f && !down)
        vertical = 320.0f;
    body.linear_velocity = { now.x, now.y, vertical };
}
