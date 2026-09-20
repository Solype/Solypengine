#include "EnemySpawnSystem.hpp"
#include "Enemy.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"
#include "physics/Velocity.hpp"

void EnemySpawnSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    _spawn_timer -= dt;
    if (_spawn_timer > 0.0f)
        return;

    std::uniform_real_distribution<float> interval_dist(1.0f, 1.6f);
    std::uniform_real_distribution<float> x_dist(-550.0f, 550.0f);
    _spawn_timer = interval_dist(_rng);

    // TransformSystem recomputes GlobalTransform from this Transform every
    // frame — the GlobalTransform{} here is just a placeholder the first
    // frame overwrites, same as every other moving entity in this engine.
    ecs::Transform transform;
    transform.set_local_position({x_dist(_rng), -380.0f, 0.0f});

    command.create_entity(
        ecs::GlobalTransform{},
        transform,
        bullethell::Enemy{},
        physics::Velocity{},
        components2d::Rect{ glm::vec2{20.0f, 20.0f}, renderer::Color::from_rgba8(255, 0, 255) },
        physics::Collider2D{ glm::vec2{10.0f, 10.0f} }
    );
}
