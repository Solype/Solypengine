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
components3d::MeshRenderer gun_mesh(Level const& level, std::size_t gun)
{
    components3d::MeshRenderer mesh;
    mesh.model = level.guns[gun];
    mesh.scale = player::kGunScale;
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
    glm::vec3 const size = std::abs(normal.z) > 0.5f ? glm::vec3{ 34.0f, 5.0f, 24.0f } : std::abs(normal.x) > 0.5f ? glm::vec3{ 5.0f, 24.0f, 34.0f } : glm::vec3{ 34.0f, 24.0f, 5.0f };
    return { size, renderer::Color::from_rgba8(214, 70, 44), 0.2f };
}

namespace {

// Holding an angle on the door nearest to the way in, away from what is `taken`;
// else where the plan puts it.
void add_target(ecs::registry& reg, Level const& level, Building::Place const& place, std::size_t index, std::vector<glm::vec3>& taken)
{
    Building const& building = level.building;
    glm::vec3 feet = on_floor(place.block, place.storey);
    float home = static_cast<float>(place.turn) * std::numbers::pi_v<float> / 4.0f;
    Building::Room const *room = building.room_at(feet);
    auto const post = room ? building.post_in(*room, start_of(building, 0), taken) : std::nullopt;
    if (post) {
        feet = post->feet;
        home = std::atan2(post->watched.y - feet.y, post->watched.x - feet.x) + std::numbers::pi_v<float> / 2.0f;
    }
    taken.push_back(feet);
    ecs::Transform transform = at(feet, glm::angleAxis(home, glm::vec3(0.0f, 0.0f, 1.0f)));
    components3d::SkeletalAnimation animation;
    animation.clip = enemy::kIdle;
    animation.time = random_between(0.0f, 3.0f);
    animation.fade = 0.15f;
    ecs::GlobalTransform global = placed(transform);
    auto const look = static_cast<std::uint8_t>(index % enemy::kModelPaths.size());
    // One in four keeps its room, the others go around.
    Target target_state{ .home = home, .scan = 0.7f, .look = look, .stays = index % 4 == 3, .rest = random_between(4.0f, 14.0f) };
    target_state.holds = post.has_value();
    target_state.held = post ? post->watched : feet;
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

void add_crate(ecs::registry& reg, glm::ivec3 block)
{
    ecs::Transform transform = at(on_floor(glm::ivec2(block) + 2, block.z) - glm::vec3(kBlock * 0.5f, kBlock * 0.5f, 0.0f));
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
    level.chunks.assign(static_cast<std::size_t>(Building::kChunks), {});
    if (!level.headless)
        add_rooms(reg, level.building);
    level.built_with_enemies = level.with_enemies;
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
        std::vector<glm::vec3> taken;
        for (glm::ivec3 const block : level.building.crates())
            taken.push_back(on_floor(glm::ivec2(block) + 2, block.z));
        for (std::size_t i = 0; level.with_enemies && i < level.building.targets().size(); ++i)
            add_target(reg, level, level.building.targets()[i], i, taken);
        for (glm::ivec3 const block : level.building.crates())
            add_crate(reg, block);
    }

    for (std::size_t const id : reg.get_components<Soldier>().used_indices()) {
        // Those of the others, on a client, are the server's to place.
        if (!reg.get_components<physics::RigidBody3D>().contains(id))
            continue;
        auto& owners = reg.get_components<net::Owner>();
        reg.get_components<ecs::Transform>()[id]->teleport(start_of(level.building, owners.contains(id) ? owners[id]->client : 0));
        reg.get_components<physics::RigidBody3D>()[id]->linear_velocity = glm::vec3(0.0f);
        auto& health = reg.get_components<Health>()[id];
        health = Health{};
        equip(*reg.get_components<Weapon>()[id], *health, reg.get_components<Soldier>()[id]->state.style.loadout);
        reg.get_components<Stance>()[id] = Stance{};
        auto& soldier = *reg.get_components<Soldier>()[id];
        soldier.stealth = Soldier::Stealth::Hidden;
        soldier.can_take_down = soldier.can_climb = false;
        soldier.past.clear();
        auto& input = *reg.get_components<input::PlayerInput>()[id];
        input.axes[controls::kYawAxis] = controls::kStartYaw;
        input.axes[controls::kPitchAxis] = 0.0f;
    }
}

}
