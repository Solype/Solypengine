#include "Level.hpp"
#include "Controls.hpp"
#include "Effects.hpp"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <numbers>
#include <random>

namespace tactical {

namespace {

// A box around what a bone moves, in the bone's axes (AttachToBone), in the
// model's units: measured on the model's vertices.
struct Part {
    char const *bone;
    BodyPart part;
    glm::vec3 half;
    glm::vec3 center;
};
constexpr Part kParts[] = {
    { "Head", BodyPart::Head, { 0.105f, 0.125f, 0.180f }, { 0.0f, 0.0f, 0.116f } },
    { "Torso", BodyPart::Torso, { 0.167f, 0.124f, 0.269f }, { 0.0f, 0.027f, 0.130f } },
    { "Hips", BodyPart::Torso, { 0.115f, 0.115f, 0.101f }, { 0.0f, 0.004f, 0.065f } },
    { "UpperArm.L", BodyPart::Arm, { 0.054f, 0.061f, 0.113f }, { -0.008f, 0.010f, 0.068f } },
    { "UpperArm.R", BodyPart::Arm, { 0.054f, 0.061f, 0.115f }, { 0.008f, 0.010f, 0.068f } },
    { "LowerArm.L", BodyPart::Arm, { 0.060f, 0.037f, 0.217f }, { 0.004f, 0.0f, 0.260f } },
    { "LowerArm.R", BodyPart::Arm, { 0.060f, 0.037f, 0.217f }, { -0.004f, 0.0f, 0.260f } },
    { "UpperLeg.L", BodyPart::Leg, { 0.095f, 0.077f, 0.252f }, { 0.0f, 0.017f, 0.177f } },
    { "UpperLeg.R", BodyPart::Leg, { 0.095f, 0.077f, 0.252f }, { 0.0f, 0.017f, 0.177f } },
    { "LowerLeg.L", BodyPart::Leg, { 0.060f, 0.072f, 0.260f }, { 0.0f, 0.020f, 0.280f } },
    { "LowerLeg.R", BodyPart::Leg, { 0.060f, 0.072f, 0.260f }, { 0.0f, 0.020f, 0.280f } },
    { "Foot.L", BodyPart::Leg, { 0.055f, 0.057f, 0.119f }, { 0.013f, -0.030f, 0.103f } },
    { "Foot.R", BodyPart::Leg, { 0.055f, 0.057f, 0.119f }, { -0.013f, -0.030f, 0.103f } },
};

}

components3d::MeshRenderer soldier_mesh(Level const& level)
{
    components3d::MeshRenderer mesh;
    mesh.model = level.soldier;
    mesh.rotation = { 0.0f, 180.0f, 0.0f };
    mesh.scale = player::kScale;
    return mesh;
}
components3d::MeshRenderer rifle_mesh(Level const& level)
{
    components3d::MeshRenderer mesh;
    mesh.model = level.rifle;
    mesh.scale = player::kRifleScale;
    return mesh;
}
components3d::MeshRenderer enemy_mesh(Level const& level, std::uint8_t look)
{
    components3d::MeshRenderer mesh;
    mesh.model = level.enemies[look % level.enemies.size()];
    mesh.rotation = { 0.0f, 180.0f, 0.0f };
    mesh.scale = enemy::kScale;
    return mesh;
}
physics::Collider3D enemy_collider()
{
    physics::Collider3D body = physics::Collider3D::capsule(30.0f, 90.0f);
    body.offset = { 0.0f, 0.0f, 90.0f };
    body.channels = channel::kSolid;
    return body;
}
components3d::AnimationLayers enemy_layers()
{
    return { { { .clip = enemy::kPointing, .from_bone = "Shoulder.R", .weight = 0.0f } } };
}
std::optional<Passing> pass_through(Stance const& stance, glm::vec3 feet, glm::vec3 from, glm::vec3 direction)
{
    // Straight up to the hips; above, turned to the side as a whole, as the
    // model's back (AppearanceSystem), up to the middle of the head.
    float const hips = hip_height(stance);
    glm::vec3 const waist(0.0f, 0.0f, hips);
    float const back_length = glm::distance(head_of(stance), waist);
    glm::vec3 const back = (head_of(stance) - waist) / back_length;
    float const legs = 0.45f * body_height(stance);
    glm::vec3 const start = from - feet;
    glm::vec3 const way = glm::normalize(direction);

    std::optional<Passing> nearest;
    float closest = 0.0f;
    // Where the shot comes closest to the line from base to base + axis * length.
    auto const cross = [&](glm::vec3 base, glm::vec3 axis, float length, bool upper) {
        glm::vec3 const w = start - base;
        float const b = glm::dot(way, axis);
        float const parallel = 1.0f - b * b;
        float const along = parallel < 1e-4f ? length : std::clamp((glm::dot(axis, w) - b * glm::dot(way, w)) / parallel, 0.0f, length);
        float const ahead = glm::dot(base + axis * along - start, way);
        float const off = glm::length(w + way * ahead - axis * along);
        if (ahead <= 0.0f || off >= kPlayerRadius || (nearest && ahead >= closest))
            return;
        // From the neck up, the head alone: not beside it, over the shoulder.
        bool const head = upper && along > back_length - 10.0f;
        if (head && off >= kHeadRadius)
            return;
        closest = ahead;
        nearest = Passing{ start + way * ahead, head ? BodyPart::Head : !upper && along < legs ? BodyPart::Leg : BodyPart::Torso };
    };
    cross(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), hips, false);
    cross(waist, back, back_length, true);
    return nearest;
}

components3d::BoneRotations bent_back() { return { { { "Abdomen", {} } } }; }

constexpr float kCrateSide = 80.0f;
components3d::Cuboid crate_look()
{
    return { glm::vec3(kCrateSide), renderer::Color::from_rgba8(176, 126, 74), 0.2f, components3d::Surface::Planks };
}
physics::Collider3D crate_collider()
{
    physics::Collider3D box = physics::Collider3D::box(glm::vec3(kCrateSide * 0.5f));
    box.offset = { 0.0f, 0.0f, kCrateSide * 0.5f };
    box.channels = channel::kSolid | channel::kDebris | channel::kShot;
    return box;
}
components3d::Cuboid charge_look(glm::vec3 normal)
{
    glm::vec3 const size = std::abs(normal.x) > 0.5f ? glm::vec3{ 5.0f, 24.0f, 34.0f } : glm::vec3{ 34.0f, 24.0f, 5.0f };
    return { size, renderer::Color::from_rgba8(214, 70, 44), 0.2f };
}

namespace {

void add_target(ecs::registry& reg, Level const& level, Building::Place const& place, std::size_t index)
{
    ecs::Transform transform = at(on_floor(place.block),
        glm::angleAxis(static_cast<float>(place.turn) * std::numbers::pi_v<float> / 4.0f, glm::vec3(0.0f, 0.0f, 1.0f)));
    components3d::SkeletalAnimation animation;
    animation.clip = enemy::kIdle;
    animation.time = random_between(0.0f, 3.0f);
    animation.fade = 0.15f;
    ecs::GlobalTransform global = placed(transform);
    float const home = static_cast<float>(place.turn) * std::numbers::pi_v<float> / 4.0f;
    auto const look = static_cast<std::uint8_t>(index % enemy::kModelPaths.size());
    // One in four keeps its room, the others go around.
    Target target_state{ .home = home, .scan = 0.7f, .look = look, .stays = index % 4 == 3, .rest = random_between(2.0f, 8.0f) };
    ecs::entity const target = reg.create_entity(std::move(global), std::move(transform), enemy_mesh(level, look), std::move(animation),
        components3d::Pose{}, enemy_layers(), bent_back(), enemy_collider(), net::Replicated{}, std::move(target_state), LevelPiece{});

    for (Part const& part : kParts) {
        physics::Collider3D box = physics::Collider3D::box(part.half * enemy::kScale);
        box.offset = part.center * enemy::kScale;
        box.channels = channel::kHitbox;
        box.is_trigger = true;
        ecs::GlobalTransform attached;
        attached._parent = target;
        reg.create_entity(std::move(attached), ecs::Transform{}, components3d::AttachToBone{ part.bone }, std::move(box),
            Hitbox{ .part = part.part, .target = target }, LevelPiece{});
    }
}

void add_crate(ecs::registry& reg, glm::ivec2 block)
{
    ecs::Transform transform = at(on_floor(block + 2) - glm::vec3(kBlock * 0.5f, kBlock * 0.5f, 0.0f));
    physics::RigidBody3D body;
    body.mass = 2.0f;
    ecs::GlobalTransform global = placed(transform);
    reg.create_entity(std::move(global), std::move(transform),
        crate_look(), crate_collider(), std::move(body), Crate{}, net::Replicated{}, LevelPiece{});
}

}

std::uint32_t random_seed()
{
    // Short enough to be given to somebody.
    return std::random_device{}() % 9999u + 1u;
}

std::uint32_t first_seed(std::vector<std::string> const& arguments)
{
    constexpr std::string_view kOption = "--seed=";
    for (std::string_view argument : arguments) {
        if (!argument.starts_with(kOption))
            continue;
        argument.remove_prefix(kOption.size());
        std::uint32_t seed = 0;
        auto const [end, error] = std::from_chars(argument.data(), argument.data() + argument.size(), seed);
        if (error == std::errc() && end == argument.data() + argument.size() && seed != 0)
            return seed;
        std::fprintf(stderr, "tactical: --seed takes a number from 1 on, not \"%.*s\"\n", static_cast<int>(argument.size()),
            argument.data());
    }
    return random_seed();
}

glm::vec3 start_of(Building const& building, net::ClientId client)
{
    // In front of the way in, side by side.
    constexpr float kAside[] = { 0.0f, 90.0f, -90.0f, 180.0f, -180.0f };
    glm::vec3 start = cell_center({ building.entrance(), 0 });
    start.x += kAside[client % 5];
    start.y = 350.0f + static_cast<float>(client / 5 % 5) * 90.0f;
    return start;
}

void add_soldier(ecs::registry& reg, ecs::entity entity)
{
    auto& collider = reg.emplace_component<physics::Collider3D>(entity, physics::Collider3D::capsule(kPlayerRadius, kPlayerHeight * 0.5f));
    collider.offset = { 0.0f, 0.0f, kPlayerHeight * 0.5f };
    collider.friction = 0.0f;
    collider.channels = channel::kSolid;
    auto& body = reg.emplace_component<physics::RigidBody3D>(entity);
    body.mass = 10.0f;
    body.lock_rotation = true;
    body.can_sleep = false;
    auto& input = reg.emplace_component<input::PlayerInput>(entity);
    input.axes[controls::kYawAxis] = controls::kStartYaw;
    reg.emplace_component<Weapon>(entity);
    reg.emplace_component<Health>(entity);
    reg.emplace_component<Stance>(entity);
    reg.emplace_component<Soldier>(entity);
}

void build_level(ecs::registry& reg, std::uint32_t seed, std::uint32_t round)
{
    std::vector<ecs::entity> gone;
    for (std::size_t const id : reg.get_components<LevelPiece>().used_indices())
        gone.push_back(reg.entity_from_index(id));
    for (ecs::entity const& entity : gone)
        reg.delete_entity(entity);

    Level& level = *reg.resource<Level>().operator->().operator->();
    level.seed = seed;
    level.round = round != 0 ? round : level.round + 1;
    level.building = Building(seed);
    // BuildingSystem fills them: it has all of it to show.
    level.chunks.assign(static_cast<std::size_t>(Building::kChunksX * Building::kChunksY), {});
    level.time = 0.0f;
    level.targets = level.with_enemies ? static_cast<int>(level.building.targets().size()) : 0;
    level.targets_down = 0;
    level.shots = 0;
    level.shots_hit = 0;
    level.message_left = 0.0f;
    level.lost = false;
    level.noises.clear();
    level.effects.clear();
    level.broken.clear();
    level.gone.clear();
    level.predicted.fill({});
    if (level.simulates()) {
        for (std::size_t i = 0; level.with_enemies && i < level.building.targets().size(); ++i)
            add_target(reg, level, level.building.targets()[i], i);
        for (glm::ivec2 const block : level.building.crates())
            add_crate(reg, block);
    }

    for (std::size_t const id : reg.get_components<Soldier>().used_indices()) {
        // Those of the others, on a client, are the server's to place.
        if (!reg.get_components<physics::RigidBody3D>().contains(id))
            continue;
        auto& owners = reg.get_components<net::Owner>();
        reg.get_components<ecs::Transform>()[id]->teleport(start_of(level.building, owners.contains(id) ? owners[id]->client : 0));
        reg.get_components<physics::RigidBody3D>()[id]->linear_velocity = glm::vec3(0.0f);
        reg.get_components<Weapon>()[id] = Weapon{};
        reg.get_components<Health>()[id] = Health{};
        reg.get_components<Stance>()[id] = Stance{};
        auto& soldier = *reg.get_components<Soldier>()[id];
        soldier.stealth = Soldier::Stealth::Hidden;
        soldier.can_take_down = soldier.can_climb = false;
        auto& input = *reg.get_components<input::PlayerInput>()[id];
        input.axes[controls::kYawAxis] = controls::kStartYaw;
        input.axes[controls::kPitchAxis] = 0.0f;
    }
}

}
