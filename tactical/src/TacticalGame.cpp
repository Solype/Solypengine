#include "TacticalGame.hpp"
#include "animation/Model.hpp"
#include "Controls.hpp"
#include "Hud.hpp"
#include "Level.hpp"
#include "Net.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "components/components2d.hpp"
#include "ecs/EngineState.hpp"
#include <algorithm>
#include "graphics/AssetStore.hpp"
#include "graphics/Environment.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "net/Transport.hpp"
#include "ui/Components.hpp"
#include "ui/Values.hpp"
#include <cmath>
#include <fstream>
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
    reg.emplace_component<components3d::MeshRenderer>(weapon, tactical::gun_mesh(level, 0));
    reg.emplace_component<components3d::NotOccluding>(weapon);
    ecs::entity const arms = add_child(reg, weapon, {});
    reg.emplace_component<components3d::MeshRenderer>(arms, tactical::gun_mesh(level, 0)).model = level.arms[0];
    reg.emplace_component<components3d::NotOccluding>(arms);
    ecs::entity const sight = add_child(reg, weapon, {});
    reg.emplace_component<tactical::SightModel>(sight);
    reg.emplace_component<components3d::MeshRenderer>(sight, tactical::gun_mesh(level, 0));
    reg.emplace_component<components3d::NotOccluding>(sight);
    // AppearanceSystem's to fill.
    reg.emplace_component<components3d::MaterialColors>(weapon);
    reg.emplace_component<components3d::MaterialColors>(arms);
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
        // All the building around: the sun would come in through the roof past it.
        environment->shadow_area = 4600.0f;
        environment->specular_strength = 0.5f;
        environment->filmic = true;
        environment->exposure = 0.85f;
        environment->ground_light = Color::from_rgba8(225, 208, 190);
        environment->sky = true;
        environment->sky_color = Color::from_rgba8(70, 120, 186);
        environment->ambient_occlusion = 0.6f;
        environment->occlusion_radius = 70.0f;
        environment->antialias = true;
        environment->vignette = 0.1f;
    }
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid()) {
        level.soldier = store->register_asset<assets::ModelAsset>(tactical::player::kModelPath);
        for (std::size_t i = 0; i < tactical::kGuns.size(); ++i) {
            level.guns[i] = store->register_asset<assets::ModelAsset>(tactical::kGuns[i].model);
            level.arms[i] = store->register_asset<assets::ModelAsset>(tactical::kGuns[i].arms);
        }
        for (std::size_t i = 0; i < tactical::kSights.size(); ++i)
            level.sights[i] = store->register_asset<assets::ModelAsset>(tactical::kSights[i].model);
        level.scope_view = store->register_asset<assets::ModelAsset>(tactical::kScopeViewPath);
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
    plane.color = Color::from_rgba8(92, 116, 66);
    plane.surface = components3d::Surface::Grass;
    plane.infinite = true;

    tactical::add_grounds(reg);

    ecs::entity const ambient = reg.create_entity();
    auto& sky = reg.emplace_component<components3d::Light>(ambient);
    sky.type = components3d::Light::Type::Ambient;
    sky.color = Color::from_rgba8(190, 205, 230);
    sky.intensity = 1.1f;
    ecs::entity const sun = reg.create_entity();
    auto& light = reg.emplace_component<components3d::Light>(sun);
    light.color = Color::from_rgba8(255, 240, 214);
    light.intensity = 2.6f;
    light.direction = { 0.45f, -0.3f, -1.0f };

    tactical::add_hud(reg, font);
    tactical::add_menus(reg, font);

    std::vector<std::string> arguments;
    if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
        arguments = state->arguments;
    level.with_enemies = std::ranges::find(arguments, "--no-enemies") == arguments.end();
    if (auto values = reg.resource<ui::Values>(); values.is_valid()) {
        // The settings, when it is loaded again to host, join or leave.
        if (values->has("robots"))
            level.with_enemies = values->text("robots") == "oui";
        if (values->has("hitboxes"))
            level.show_hitboxes = values->text("hitboxes") == "oui";
        // Kept in a file from one launch to the next.
        constexpr std::string_view kProfile = "--profile=";
        level.style_file = "./games/tactical/player.cfg";
        for (std::string const& argument : arguments)
            if (argument.starts_with(kProfile))
                level.style_file = argument.substr(kProfile.size());
        if (values->has("style")) {
            level.style = tactical::style_from(values->text("style"));
        } else if (!level.headless) {
            std::string line;
            std::ifstream file(level.style_file);
            std::getline(file, line);
            level.style = tactical::style_from(line);
        }
        // A building asked for by its number is played at once.
        bool const asked = std::ranges::any_of(arguments, [](std::string const& argument) { return argument.starts_with("--seed="); });
        if (!level.headless && level.mode == net::Mode::Offline && (!asked || !values->text("to_menu").empty()))
            level.screen = tactical::Screen::Main;
        std::string lan;
        if (level.mode == net::Mode::Server && !level.headless) {
            std::string const bound = reg.resource<net::Network>()->summary().address;
            lan = net::UdpTransport::lan_address();
            if (!lan.empty())
                lan += bound.substr(std::min(bound.rfind(':'), bound.size()));
        }
        values->set("lan", lan);
    }
    // A client waits for the server's.
    if (level.simulates())
        tactical::build_level(reg, tactical::first_seed(arguments));
}
