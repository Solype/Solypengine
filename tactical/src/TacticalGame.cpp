#include "TacticalGame.hpp"
#include "Controls.hpp"
#include "Level.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "components/components2d.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Environment.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "ui/Components.hpp"
#include <string>

// The beginning of a tactical FPS, solo: a building made from a seed, robots
// to bring down in it, walls that can be shot through or blown up. See
// Building.hpp for the walls, Level.hpp for the game under way, systems/ for
// the rest.
namespace {

using renderer::Color;

Color const kSky = Color::from_rgba8(150, 176, 204);

ecs::entity add_child(ecs::registry& reg, ecs::entity parent, glm::vec3 position)
{
    ecs::entity const entity = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(entity)._parent = parent;
    reg.emplace_component<ecs::Transform>(entity).set_local_position(position);
    return entity;
}

// Its top is at the height of its origin, the sight above. Forward is -y.
void add_weapon(ecs::registry& reg, ecs::entity view)
{
    ecs::entity const weapon = add_child(reg, view, { 14.0f, -32.0f, -15.0f });
    reg.emplace_component<tactical::WeaponModel>(weapon);
    struct Piece {
        glm::vec3 position; // the middle of its underside
        glm::vec3 size;     // across, up, along
        Color color;
    };
    Color const black = Color::from_rgba8(38, 40, 46);
    Color const grey = Color::from_rgba8(70, 74, 82);
    Piece const pieces[] = {
        { { 0.0f, 0.0f, -6.0f }, { 4.0f, 6.0f, 30.0f }, black },
        { { 0.0f, -26.0f, -4.5f }, { 2.2f, 2.2f, 24.0f }, grey },
        { { 0.0f, -20.0f, -5.5f }, { 4.2f, 4.2f, 12.0f }, grey },
        { { 0.0f, -4.0f, -18.0f }, { 2.6f, 12.0f, 5.0f }, grey },
        { { 0.0f, 9.0f, -14.0f }, { 2.6f, 8.0f, 4.0f }, black },
        { { 0.0f, -34.0f, -2.4f }, { 0.5f, 4.4f, 0.8f }, Color::from_rgba8(255, 120, 60) },
        { { -1.4f, 6.0f, 0.0f }, { 0.7f, 2.0f, 0.8f }, black },
        { { 1.4f, 6.0f, 0.0f }, { 0.7f, 2.0f, 0.8f }, black },
    };
    for (Piece const& piece : pieces) {
        ecs::entity const entity = add_child(reg, weapon, piece.position);
        reg.emplace_component<components3d::Cuboid>(entity, piece.size, piece.color, 0.4f);
        reg.emplace_component<components3d::NotOccluding>(entity);
    }
}

void add_label(ecs::registry& reg, glm::vec2 anchor, glm::vec2 offset, float size, std::string const& text)
{
    ecs::entity const entity = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(entity);
    reg.emplace_component<ecs::Transform>(entity);
    ui::Box box;
    box.anchor = box.pivot = anchor;
    box.offset = offset;
    reg.emplace_component<ui::Box>(entity, box);
    components2d::Text label;
    label.size = size;
    reg.emplace_component<components2d::Text>(entity, label);
    reg.emplace_component<ui::Label>(entity, ui::Label{ text });
}

void add_crosshair(ecs::registry& reg)
{
    for (glm::vec4 const& bar : { glm::vec4{ -10, 0, 8, 2 }, glm::vec4{ 10, 0, 8, 2 }, glm::vec4{ 0, -10, 2, 8 }, glm::vec4{ 0, 10, 2, 8 } }) {
        ecs::entity const entity = reg.create_entity();
        reg.emplace_component<ecs::GlobalTransform>(entity);
        reg.emplace_component<ecs::Transform>(entity);
        ui::Box box;
        box.anchor = box.pivot = { 0.5f, 0.5f };
        box.offset = { bar.x, bar.y };
        box.width = box.height = ui::Box::Size::Pixels;
        box.size = { bar.z, bar.w };
        reg.emplace_component<ui::Box>(entity, box);
        reg.emplace_component<components2d::Rect>(entity, glm::vec2{ bar.z, bar.w }, Color::White);
        reg.emplace_component<tactical::Crosshair>(entity);
    }
}

}

void TacticalGame::on_init(ecs::registry& reg)
{
    auto& level = reg.emplace_resource<tactical::Level>();

    if (auto window = reg.resource<renderer::WindowInfo>(); window.is_valid()) {
        // It's the pause key.
        window->close_on_escape = false;
        window->clear_color = kSky;
    }
    if (auto environment = reg.resource<renderer::Environment>(); environment.is_valid()) {
        environment->fog = true;
        environment->fog_color = kSky;
        environment->fog_start = 3000.0f;
        environment->fog_end = 7000.0f;
        environment->shadows = true;
        environment->shadow_area = 2400.0f;
        environment->specular_strength = 0.2f;
    }
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid()) {
        level.robot = store->register_asset<assets::ModelAsset>(tactical::robot::kModelPath);
        auto const sound = [&store](char const *name) {
            return store->register_asset<assets::SoundAsset>(std::string("./games/tactical/") + name + ".wav");
        };
        level.sounds = { sound("shot"), sound("impact"), sound("hit"), sound("breach"), sound("reload") };
    }

    level.player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(level.player);
    reg.emplace_component<ecs::Transform>(level.player);
    auto& collider = reg.emplace_component<physics::Collider3D>(level.player,
        physics::Collider3D::capsule(tactical::kPlayerRadius, tactical::kPlayerHeight * 0.5f));
    collider.offset = { 0.0f, 0.0f, tactical::kPlayerHeight * 0.5f };
    collider.friction = 0.0f;
    collider.channels = tactical::channel::kSolid;
    auto& body = reg.emplace_component<physics::RigidBody3D>(level.player);
    body.mass = 10.0f;
    body.lock_rotation = true;
    body.can_sleep = false;
    reg.emplace_component<input::PlayerInput>(level.player);
    reg.emplace_component<input::InputBindings>(level.player, tactical::controls::bindings());
    reg.emplace_component<tactical::Weapon>(level.player);

    // ViewSystem turns it, at every frame.
    level.view = add_child(reg, level.player, { 0.0f, 0.0f, tactical::kEyeHeight });
    reg.emplace_component<ecs::DrawnRotation>(level.view);
    auto& camera = reg.emplace_component<components3d::Camera>(level.view);
    camera.distance = 0.0f;
    camera.pitch = 0.0f;
    camera.fov = 70.0f;
    camera.near_plane = 2.0f;
    camera.far_plane = 8000.0f;
    add_weapon(reg, level.view);

    ecs::entity const ground = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(ground);
    reg.emplace_component<ecs::Transform>(ground);
    auto& floor = reg.emplace_component<physics::Collider3D>(ground, physics::Collider3D::plane());
    floor.channels = tactical::channel::kSolid | tactical::channel::kDebris | tactical::channel::kShot;
    floor.friction = 0.8f;
    auto& plane = reg.emplace_component<components3d::Plane>(ground);
    plane.size = { 16000.0f, 16000.0f };
    plane.color = Color::from_rgba8(112, 118, 112);
    plane.checker_color = Color::from_rgba8(104, 110, 105);
    plane.tile_size = 200.0f;
    plane.infinite = true;

    ecs::entity const ambient = reg.create_entity();
    auto& sky = reg.emplace_component<components3d::Light>(ambient);
    sky.type = components3d::Light::Type::Ambient;
    sky.color = Color::from_rgba8(190, 205, 230);
    sky.intensity = 0.5f;
    ecs::entity const sun = reg.create_entity();
    auto& light = reg.emplace_component<components3d::Light>(sun);
    light.color = Color::from_rgba8(255, 240, 214);
    light.intensity = 0.8f;
    light.direction = { 0.45f, -0.3f, -1.0f };

    add_label(reg, { 0.0f, 0.0f }, { 20.0f, 16.0f }, 22.0f, "{objective}");
    add_label(reg, { 0.0f, 1.0f }, { 20.0f, -16.0f }, 16.0f, "{help}");
    add_label(reg, { 1.0f, 1.0f }, { -20.0f, -16.0f }, 30.0f, "{ammo}");
    add_label(reg, { 0.5f, 0.58f }, { 0.0f, 0.0f }, 22.0f, "{message}");
    add_label(reg, { 0.5f, 0.35f }, { 0.0f, 0.0f }, 36.0f, "{banner}");
    add_crosshair(reg);

    std::vector<std::string> arguments;
    if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
        arguments = state->arguments;
    tactical::build_level(reg, tactical::first_seed(arguments));
}
