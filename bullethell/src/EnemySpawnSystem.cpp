#include "EnemySpawnSystem.hpp"
#include "Enemy.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"
#include "physics/Velocity.hpp"

EnemySpawnSystem::EnemySpawnSystem(ecs::entity player, std::string archer_texture_path)
    : _player(player), _archer_texture(std::move(archer_texture_path))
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

    renderer::AssetId archer_texture = _archer_texture.get(sys_con.resource<assets::AssetStore>());

    std::uniform_real_distribution<float> interval_dist(1.0f, 1.6f);
    std::uniform_real_distribution<float> x_dist(-550.0f, 550.0f);
    _spawn_timer = interval_dist(_rng);

    // Relative to the player, not a fixed world position — the camera
    // follows the player now, so "near the top of the arena" has to mean
    // near the top of whatever's currently on screen.
    // TransformSystem recomputes GlobalTransform from this Transform every
    // frame — the GlobalTransform{} here is just a placeholder the first
    // frame overwrites, same as every other moving entity in this engine.
    ecs::Transform transform;
    transform.set_local_position({player_pos.x + x_dist(_rng), player_pos.y - 380.0f, 0.0f});
    // Native sprite size is 16x16, a bit small to read at a glance —
    // scaled up to roughly match the old 20x20 placeholder Rect.
    transform.set_local_scale({1.25f, 1.25f, 1.25f});

    components2d::Sprite sprite;
    sprite.texture = archer_texture;
    sprite.origin = { 8.0f, 8.0f }; // frame center, so it pivots/positions like the old Rect did

    components2d::SpriteAnimation anim;
    anim.frame_size = { 16.0f, 16.0f };
    anim.frame_count = 4;
    anim.columns = 4;
    anim.frame_duration = 0.2f; // matches BrittleArcher.gif's own per-frame delay

    command.create_entity(
        ecs::GlobalTransform{},
        transform,
        bullethell::Enemy{},
        physics::Velocity{},
        sprite,
        anim,
        components2d::SpriteFrame{}, // placeholder; SpriteAnimationSystem fills it in
        physics::Collider2D{ glm::vec2{10.0f, 10.0f} }
    );
}
