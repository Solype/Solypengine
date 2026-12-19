#include "WorldVisualSystem.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include <utility>

namespace bullethell {

void WorldVisualSystem::setup(ecs::SystemSetup& setup)
{
    // Update systems run in the order they were added, the plugins' first:
    // after net::ReplicationSystem, so what the snapshot created is drawn
    // at once.
    setup.only_if(is_client);
}

void WorldVisualSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto world = sys.resource<World>();
    if (!world.is_valid())
        return;

    auto& globals = sys.components<ecs::GlobalTransform>();
    auto& meshes = sys.components<components3d::MeshRenderer>();
    auto& spheres = sys.components<components3d::Sphere3D>();
    auto& cuboids = sys.components<components3d::Cuboid>();

    auto placed = [&](ecs::entity entity) {
        if (!globals.contains(entity))
            command.add_component(entity, ecs::GlobalTransform {});
    };

    for (auto [entity, enemy] : sys.query<Enemy>()) {
        if (meshes.contains(entity))
            continue;
        placed(entity);
        components3d::MeshRenderer mesh;
        mesh.model = world->robot_model;
        mesh.rotation = robot::kRotation;
        mesh.scale = robot::kScale;
        command.add_component(entity, std::move(mesh));
        command.add_component(entity, enemy_marker_text());
        command.add_component(entity, enemy_marker_anchor());
    }

    auto bullet = [&](ecs::entity entity, renderer::Color color) {
        if (spheres.contains(entity))
            return;
        placed(entity);
        command.add_component(entity, components3d::Sphere3D { 4.0f, color });
        command.add_component(entity, components3d::NotOccluding {});
    };
    for (auto [entity, tag] : sys.query<PlayerBullet>())
        bullet(entity, renderer::Color::White);
    for (auto [entity, tag] : sys.query<EnemyBullet>())
        bullet(entity, renderer::Color::Red);

    // Same looks as scenes/arena.json's crates and balls.
    for (auto [entity, look] : sys.query<PropLook>()) {
        if (cuboids.contains(entity) || spheres.contains(entity))
            continue;
        placed(entity);
        if (look.kind == PropLook::Kind::Ball) {
            command.add_component(entity, components3d::Sphere3D { look.size, renderer::Color::from_rgba8(235, 120, 40), 1.5f });
            continue;
        }
        command.add_component(entity,
            components3d::Cuboid { glm::vec3 { look.size }, renderer::Color::from_rgba8(150, 105, 62), 0.2f });
        if (look.kind == PropLook::Kind::Screen && world->diegetic) {
            components3d::Material material;
            material.texture = world->diegetic->feed;
            command.add_component(entity, std::move(material));
        }
    }

    auto stats = sys.resource<Stats>();
    auto controls = sys.resource<ArenaControls>();
    for (auto [entity, arena] : sys.query<ArenaState>()) {
        if (stats.is_valid()) {
            stats->survived_time = arena.survived_time;
            stats->kills = arena.kills;
        }
        if (controls.is_valid()) {
            controls->night = arena.night;
            // Shown on the terminal; the server alone drops robots.
            controls->auto_spawn = arena.auto_spawn;
            // DungeonSystem builds the same walls as the server from it.
            controls->dungeon_seed = arena.dungeon_seed;
        }
    }
}

}
