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

void add_target(ecs::registry& reg, Level const& level, Building::Place const& place)
{
    ecs::Transform transform = at(cell_center(place.cell),
        glm::angleAxis(static_cast<float>(place.turn) * std::numbers::pi_v<float> / 4.0f, glm::vec3(0.0f, 0.0f, 1.0f)));
    components3d::MeshRenderer mesh;
    mesh.model = level.robot;
    mesh.rotation = { 0.0f, 180.0f, 0.0f };
    mesh.scale = robot::kScale;
    components3d::SkeletalAnimation animation;
    animation.clip = robot::kIdle;
    animation.time = random_between(0.0f, 3.0f);
    animation.fade = 0.15f;
    physics::Collider3D body = physics::Collider3D::capsule(30.0f, 80.0f);
    body.offset = { 0.0f, 0.0f, 80.0f };
    body.channels = channel::kSolid;
    ecs::GlobalTransform global = placed(transform);
    ecs::entity const target = reg.create_entity(std::move(global), std::move(transform), std::move(mesh), std::move(animation),
        components3d::Pose{}, components3d::BoneRotations{ { { "Abdomen", {} } } }, std::move(body), Target{}, LevelPiece{});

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

void add_crate(ecs::registry& reg, glm::ivec2 cell)
{
    constexpr float kSide = 80.0f;
    ecs::Transform transform = at(cell_center(cell));
    physics::Collider3D box = physics::Collider3D::box(glm::vec3(kSide * 0.5f));
    box.offset = { 0.0f, 0.0f, kSide * 0.5f };
    box.channels = channel::kSolid | channel::kDebris | channel::kShot;
    physics::RigidBody3D body;
    body.mass = 2.0f;
    ecs::GlobalTransform global = placed(transform);
    reg.create_entity(std::move(global), std::move(transform),
        components3d::Cuboid{ glm::vec3(kSide), renderer::Color::from_rgba8(134, 92, 52), 0.2f }, std::move(box), std::move(body),
        LevelPiece{});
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

void build_level(ecs::registry& reg, std::uint32_t seed)
{
    std::vector<ecs::entity> gone;
    for (std::size_t const id : reg.get_components<LevelPiece>().used_indices())
        gone.push_back(reg.entity_from_index(id));
    for (ecs::entity const& entity : gone)
        reg.delete_entity(entity);

    Level& level = *reg.resource<Level>().operator->().operator->();
    level.seed = seed;
    level.building = Building(seed);
    // BuildingSystem fills them: it has all of it to show.
    level.chunks.assign(static_cast<std::size_t>(Building::kChunksX * Building::kChunksY), {});
    level.time = 0.0f;
    level.targets = static_cast<int>(level.building.targets().size());
    level.targets_down = 0;
    level.shots = 0;
    level.shots_hit = 0;
    level.message_left = 0.0f;
    for (auto const& place : level.building.targets())
        add_target(reg, level, place);
    for (glm::ivec2 const cell : level.building.crates())
        add_crate(reg, cell);

    // In front of the way in, facing it.
    glm::vec3 start = cell_center({ level.building.entrance(), 0 });
    start.y = 350.0f;
    reg.get_components<ecs::Transform>()[level.player]->teleport(start);
    reg.get_components<physics::RigidBody3D>()[level.player]->linear_velocity = glm::vec3(0.0f);
    reg.get_components<Weapon>()[level.player] = Weapon{};
    auto& input = *reg.get_components<input::PlayerInput>()[level.player];
    input.axes[controls::kYawAxis] = controls::kStartYaw;
    input.axes[controls::kPitchAxis] = 0.0f;
}

}
