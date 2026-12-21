#include "TacticalGame.hpp"
#include "animation/Model.hpp"
#include "Controls.hpp"
#include "Level.hpp"
#include "Net.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "components/components2d.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Environment.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "ui/Components.hpp"
#include <cmath>
#include <string>

// The beginning of a tactical FPS, solo: a building made from a seed, robots
// to bring down in it, walls that can be shot through or blown up. See
// Building.hpp for the walls, Level.hpp for the game under way, systems/ for
// the rest.
namespace {

using renderer::Color;

Color const kSky = Color::from_rgba8(196, 210, 222);

ecs::entity add_child(ecs::registry& reg, ecs::entity parent, glm::vec3 position)
{
    ecs::entity const entity = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(entity)._parent = parent;
    reg.emplace_component<ecs::Transform>(entity).set_local_position(position);
    return entity;
}

// Forward is -y.
void add_weapon(ecs::registry& reg, tactical::Level const& level, ecs::entity view)
{
    ecs::entity const weapon = add_child(reg, view, {});
    reg.emplace_component<tactical::WeaponModel>(weapon);
    reg.emplace_component<components3d::MeshRenderer>(weapon, tactical::rifle_mesh(level));
    reg.emplace_component<components3d::NotOccluding>(weapon);
    ecs::entity const arms = add_child(reg, weapon, {});
    auto& mesh = reg.emplace_component<components3d::MeshRenderer>(arms, tactical::rifle_mesh(level));
    mesh.model = level.arms;
    reg.emplace_component<components3d::NotOccluding>(arms);
}

void add_label(ecs::registry& reg, renderer::AssetId font, glm::vec2 anchor, glm::vec2 offset, float size, std::string const& text)
{
    ecs::entity const entity = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(entity);
    reg.emplace_component<ecs::Transform>(entity);
    ui::Box box;
    box.anchor = box.pivot = anchor;
    box.offset = offset;
    reg.emplace_component<ui::Box>(entity, box);
    components2d::Text label;
    label.font = font;
    label.size = size;
    reg.emplace_component<components2d::Text>(entity, label);
    reg.emplace_component<ui::Label>(entity, ui::Label{ text });
}

void add_hurt_overlay(ecs::registry& reg)
{
    ecs::entity const entity = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(entity);
    reg.emplace_component<ecs::Transform>(entity);
    ui::Box box;
    box.width = box.height = ui::Box::Size::Percent;
    box.layer = -1;
    reg.emplace_component<ui::Box>(entity, box);
    reg.emplace_component<components2d::Rect>(entity, glm::vec2(0.0f), Color(0.0f, 0.0f, 0.0f, 0.0f));
    reg.emplace_component<tactical::HurtOverlay>(entity);
}

// From the middle of the screen.
ecs::entity add_bar(ecs::registry& reg, glm::vec2 offset, glm::vec2 size, Color color)
{
    ecs::entity const entity = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(entity);
    reg.emplace_component<ecs::Transform>(entity);
    ui::Box box;
    box.anchor = box.pivot = { 0.5f, 0.5f };
    box.offset = offset;
    box.width = box.height = ui::Box::Size::Pixels;
    box.size = size;
    reg.emplace_component<ui::Box>(entity, box);
    reg.emplace_component<components2d::Rect>(entity, size, color);
    return entity;
}

void add_crosshair(ecs::registry& reg)
{
    for (glm::vec4 const& bar : { glm::vec4{ -10, 0, 8, 2 }, glm::vec4{ 10, 0, 8, 2 }, glm::vec4{ 0, -10, 2, 8 }, glm::vec4{ 0, 10, 2, 8 } })
        reg.emplace_component<tactical::Crosshair>(add_bar(reg, { bar.x, bar.y }, { bar.z, bar.w }, Color::White));

    // The sight's: a dot, a ring around it, four marks.
    Color const red = Color::from_rgba8(255, 50, 36);
    constexpr float kRing = 22.0f;
    constexpr int kSteps = 48;
    reg.emplace_component<tactical::Reticle>(add_bar(reg, {}, glm::vec2(4.0f), red));
    for (int i = 0; i < kSteps; ++i) {
        float const angle = glm::radians(360.0f) * static_cast<float>(i) / static_cast<float>(kSteps);
        reg.emplace_component<tactical::Reticle>(add_bar(reg, glm::vec2(std::cos(angle), std::sin(angle)) * kRing, glm::vec2(2.0f), red));
    }
    for (glm::vec2 const side : { glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1) })
        reg.emplace_component<tactical::Reticle>(add_bar(reg, side * (kRing + 4.0f), glm::abs(side) * 6.0f + 2.0f, red));
}

}

void TacticalGame::on_init(ecs::registry& reg)
{
    auto& level = reg.emplace_resource<tactical::Level>();
    if (auto network = reg.resource<net::Network>(); network.is_valid())
        level.mode = network->mode();
    if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
        level.headless = state->headless;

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
        environment->specular_strength = 0.5f;
        environment->filmic = true;
        environment->exposure = 0.62f;
        environment->ground_light = Color::from_rgba8(190, 165, 140);
        environment->sky = true;
        environment->sky_color = Color::from_rgba8(70, 120, 186);
        environment->ambient_occlusion = 0.9f;
        environment->occlusion_radius = 70.0f;
        environment->antialias = true;
        environment->vignette = 0.35f;
    }
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid()) {
        level.soldier = store->register_asset<assets::ModelAsset>(tactical::player::kModelPath);
        level.rifle = store->register_asset<assets::ModelAsset>(tactical::player::kRiflePath);
        level.arms = store->register_asset<assets::ModelAsset>(tactical::player::kArmsPath);
        // Read now: at the first tick, it would freeze the game.
        auto models = reg.resource<anim::Models>();
        models->load(tactical::player::kModelPath);
        for (std::size_t i = 0; i < level.enemies.size(); ++i) {
            level.enemies[i] = store->register_asset<assets::ModelAsset>(tactical::enemy::kModelPaths[i]);
            models->load(tactical::enemy::kModelPaths[i]);
        }
        level.enemy_weapon = store->register_asset<assets::ModelAsset>(tactical::enemy::kWeaponPath);
        auto const sound = [&store](char const *name) {
            return store->register_asset<assets::SoundAsset>(std::string("./games/tactical/") + name + ".wav");
        };
        level.sounds = { sound("shot"), sound("impact"), sound("hit"), sound("breach"), sound("reload"), sound("hurt"), sound("smash") };
    }

    renderer::AssetId font{ 0 };
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid())
        font = store->register_asset<assets::FontAsset>("./games/tactical/LiberationSans-Bold.ttf");

    level.player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(level.player);
    reg.emplace_component<ecs::Transform>(level.player);
    // A dedicated server has nobody at it.
    if (!level.headless || level.mode != net::Mode::Server) {
        tactical::add_soldier(reg, level.player);
        reg.emplace_component<input::InputBindings>(level.player, tactical::controls::bindings());
        if (level.mode == net::Mode::Server)
            reg.emplace_component<net::Replicated>(level.player);
        if (level.mode == net::Mode::Client) {
            reg.emplace_component<net::LocalAvatar>(level.player);
            reg.emplace_component<net::InputBuffer>(level.player);
        }
    }
    tactical::register_replication(reg.emplace_resource<net::Replication>());
    if (level.simulates()) {
        ecs::entity const mission = reg.create_entity();
        reg.emplace_component<tactical::Mission>(mission);
        reg.emplace_component<net::Replicated>(mission);
    }

    // ViewSystem turns it, at every frame.
    level.view = add_child(reg, level.player, { 0.0f, 0.0f, tactical::kEyeHeight });
    reg.emplace_component<ecs::DrawnRotation>(level.view);
    auto& camera = reg.emplace_component<components3d::Camera>(level.view);
    camera.distance = 0.0f;
    camera.pitch = 0.0f;
    camera.fov = 70.0f;
    camera.near_plane = 2.0f;
    camera.far_plane = 8000.0f;
    add_weapon(reg, level, level.view);

    ecs::entity const ground = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(ground);
    reg.emplace_component<ecs::Transform>(ground);
    auto& floor = reg.emplace_component<physics::Collider3D>(ground, physics::Collider3D::plane());
    floor.channels = tactical::channel::kSolid | tactical::channel::kDebris | tactical::channel::kShot;
    floor.friction = 0.8f;
    auto& plane = reg.emplace_component<components3d::Plane>(ground);
    plane.size = { 16000.0f, 16000.0f };
    plane.color = Color::from_rgba8(128, 130, 124);
    plane.surface = components3d::Surface::Concrete;
    plane.infinite = true;

    // Tiles inside, on the ground: nothing to collide with.
    glm::vec3 const low = tactical::block_corner({ 0, 0, 0 });
    glm::vec3 const high = tactical::block_corner(tactical::kBlocks);
    ecs::entity const inside = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(inside);
    reg.emplace_component<ecs::Transform>(inside).set_local_position({ (low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, 0.8f });
    auto& tiles = reg.emplace_component<components3d::Plane>(inside);
    tiles.size = glm::vec2(high - low) - glm::vec2(tactical::kBlock);
    tiles.color = Color::from_rgba8(150, 142, 130);
    tiles.surface = components3d::Surface::Tiles;
    tiles.specular = 0.5f;

    ecs::entity const ambient = reg.create_entity();
    auto& sky = reg.emplace_component<components3d::Light>(ambient);
    sky.type = components3d::Light::Type::Ambient;
    sky.color = Color::from_rgba8(190, 205, 230);
    sky.intensity = 0.8f;
    ecs::entity const sun = reg.create_entity();
    auto& light = reg.emplace_component<components3d::Light>(sun);
    light.color = Color::from_rgba8(255, 240, 214);
    light.intensity = 2.6f;
    light.direction = { 0.45f, -0.3f, -1.0f };

    add_label(reg, font, { 0.0f, 0.0f }, { 20.0f, 16.0f }, 22.0f, "{objective}");
    add_label(reg, font, { 0.0f, 1.0f }, { 20.0f, -16.0f }, 15.0f, "{help}");
    add_label(reg, font, { 1.0f, 1.0f }, { -20.0f, -16.0f }, 30.0f, "{ammo}");
    add_label(reg, font, { 1.0f, 1.0f }, { -20.0f, -56.0f }, 30.0f, "{health}");
    add_label(reg, font, { 1.0f, 0.0f }, { -20.0f, 16.0f }, 22.0f, "{stealth}");
    add_label(reg, font, { 0.5f, 0.58f }, { 0.0f, 0.0f }, 22.0f, "{message}");
    add_label(reg, font, { 0.5f, 0.35f }, { 0.0f, 0.0f }, 36.0f, "{banner}");
    add_crosshair(reg);
    add_hurt_overlay(reg);

    std::vector<std::string> arguments;
    if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
        arguments = state->arguments;
    // A client waits for the server's.
    if (level.simulates())
        tactical::build_level(reg, tactical::first_seed(arguments));
}
