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
    { "Head", BodyPart::Head, { 1.25f, 1.25f, 0.80f }, { 0.0f, 0.0f, 0.66f } },
    { "Hips", BodyPart::Torso, { 0.72f, 0.66f, 0.80f }, { 0.0f, 0.05f, 0.74f } },
    { "UpperArm.L", BodyPart::Arm, { 0.14f, 0.14f, 0.38f }, { 0.0f, 0.0f, 0.36f } },
    { "UpperArm.R", BodyPart::Arm, { 0.14f, 0.14f, 0.38f }, { 0.0f, 0.0f, 0.36f } },
    { "LowerArm.L", BodyPart::Arm, { 0.33f, 0.37f, 0.60f }, { 0.0f, 0.0f, 0.68f } },
    { "LowerArm.R", BodyPart::Arm, { 0.33f, 0.37f, 0.60f }, { 0.0f, 0.0f, 0.68f } },
    { "UpperLeg.L", BodyPart::Leg, { 0.13f, 0.14f, 0.35f }, { 0.0f, 0.03f, 0.40f } },
    { "UpperLeg.R", BodyPart::Leg, { 0.13f, 0.14f, 0.35f }, { 0.0f, 0.03f, 0.40f } },
    { "LowerLeg.L", BodyPart::Leg, { 0.28f, 0.27f, 0.38f }, { 0.0f, -0.05f, 0.50f } },
    { "LowerLeg.R", BodyPart::Leg, { 0.28f, 0.27f, 0.38f }, { 0.0f, -0.05f, 0.50f } },
    { "Foot.L", BodyPart::Leg, { 0.25f, 0.14f, 0.47f }, { 0.0f, 0.09f, 0.37f } },
    { "Foot.R", BodyPart::Leg, { 0.25f, 0.14f, 0.47f }, { 0.0f, 0.09f, 0.37f } },
};

}

components3d::MeshRenderer robot_mesh(Level const& level)
{
    components3d::MeshRenderer mesh;
    mesh.model = level.robot;
    mesh.rotation = { 0.0f, 180.0f, 0.0f };
    mesh.scale = robot::kScale;
    return mesh;
}
physics::Collider3D robot_collider()
{
    physics::Collider3D body = physics::Collider3D::capsule(30.0f, 80.0f);
    body.offset = { 0.0f, 0.0f, 80.0f };
    body.channels = channel::kSolid;
    return body;
}
components3d::BoneRotations robot_turns() { return { { { "Abdomen", {} }, { "UpperArm.R", {} } } }; }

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

void add_target(ecs::registry& reg, Level const& level, Building::Place const& place)
{
    ecs::Transform transform = at(on_floor(place.block),
        glm::angleAxis(static_cast<float>(place.turn) * std::numbers::pi_v<float> / 4.0f, glm::vec3(0.0f, 0.0f, 1.0f)));
    components3d::SkeletalAnimation animation;
    animation.clip = robot::kIdle;
    animation.time = random_between(0.0f, 3.0f);
    animation.fade = 0.15f;
    ecs::GlobalTransform global = placed(transform);
    ecs::entity const target = reg.create_entity(std::move(global), std::move(transform), robot_mesh(level), std::move(animation),
        components3d::Pose{}, robot_turns(), robot_collider(), net::Replicated{}, Target{ .home = static_cast<float>(place.turn) * std::numbers::pi_v<float> / 4.0f, .scan = 0.7f }, LevelPiece{});

    for (Part const& part : kParts) {
        physics::Collider3D box = physics::Collider3D::box(part.half * robot::kScale);
        box.offset = part.center * robot::kScale;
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
    level.targets = static_cast<int>(level.building.targets().size());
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
        for (auto const& place : level.building.targets())
            add_target(reg, level, place);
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
