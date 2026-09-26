#include "EnemySpawnSystem.hpp"
#include "Enemy.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include "components/Collider2D.hpp"
#include "components/RigidBody.hpp"
#include "components/Velocity.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

EnemySpawnSystem::EnemySpawnSystem(ecs::entity player)
    : _player(player)
{
}

void EnemySpawnSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    _spawn_timer -= dt;
    if (_spawn_timer > 0.0f)
        return;

    auto &player_transform = sys_con.get<ecs::Transform>(_player);
    if (!player_transform)
        return;
    Vec3 player_pos = player_transform->get_local_position();

    auto window_info = sys_con.resource<renderer::WindowInfo>();
    float half_width = window_info.is_valid() ? window_info->width / 2.0f : 640.0f;
    float half_height = window_info.is_valid() ? window_info->height / 2.0f : 360.0f;

    std::uniform_real_distribution<float> interval_dist(1.0f, 1.6f);
    std::uniform_real_distribution<float> angle_dist(0.0f, 2.0f * std::numbers::pi_v<float>);
    _spawn_timer = interval_dist(_rng);

    // A random direction all the way around the player (not just from
    // the top), at whatever distance along that direction clears the
    // window's edge — so it always spawns just off-screen regardless of
    // which way it's coming from, not only when the offset happens to be
    // mostly vertical.
    float angle = angle_dist(_rng);
    float dir_x = std::cos(angle);
    float dir_y = std::sin(angle);
    constexpr float kMargin = 40.0f;
    float edge_x = std::abs(dir_x) > 0.0001f ? half_width / std::abs(dir_x) : std::numeric_limits<float>::infinity();
    float edge_y = std::abs(dir_y) > 0.0001f ? half_height / std::abs(dir_y) : std::numeric_limits<float>::infinity();
    float radius = std::min(edge_x, edge_y) + kMargin;

    // Relative to the player, not a fixed world position — the camera
    // follows the player now, so "just past the window's edge" has to
    // mean just past the edge of whatever's currently on screen.
    // TransformSystem recomputes GlobalTransform from this Transform every
    // frame — the GlobalTransform{} here is just a placeholder the first
    // frame overwrites, same as every other moving entity in this engine.
    ecs::Transform transform;
    transform.set_local_position({player_pos.x + dir_x * radius, player_pos.y + dir_y * radius, 0.0f});

    command.create_entity(
        ecs::GlobalTransform{},
        transform,
        bullethell::Enemy{},
        physics::Velocity{},
        components3d::Cuboid{ glm::vec3{20.0f, 20.0f, 20.0f}, renderer::Color::from_rgba8(200, 40, 40) },
        physics::Collider2D{ glm::vec2{10.0f, 10.0f} },
        // The player has no RigidBody, so this only ever resolves against
        // other enemies: without it, a pack chasing the same player point
        // just stacks perfectly on top of each other; with it, CollisionSystem
        // pushes overlapping enemies apart every frame, so a swarm visibly
        // jostles/spreads out instead of overlapping into one cube.
        physics::RigidBody{}
    );
}
