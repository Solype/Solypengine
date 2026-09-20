#include "BulletHellGame.hpp"
#include "Bullet.hpp"
#include "BulletCleanupSystem.hpp"
#include "Enemy.hpp"
#include "EnemyAISystem.hpp"
#include "EnemySpawnSystem.hpp"
#include "PlayerBulletHitSystem.hpp"
#include "PlayerControlSystem.hpp"
#include "PlayerHitSystem.hpp"
#include "RestartSystem.hpp"
#include "Stats.hpp"
#include "StatsDisplaySystem.hpp"
#include "ecs/Entity.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "nativesytems/CollisionSystem.hpp"
#include "physics/Collider2D.hpp"
#include "physics/Velocity.hpp"
#include <memory>

// ZQSD to move, mouse to aim, hold the left mouse button to fire. Enemies
// spawn from the top and steer straight for the player, firing aimed
// shots on their own timer; touching one (or its bullets) ends the run —
// press Enter to start over. Two scores: how long you survived, and how
// many enemies you killed along the way.
void BulletHellGame::on_init(ecs::registry& reg)
{
    reg.register_component<bullethell::Enemy>();
    reg.register_component<bullethell::PlayerBullet>();
    reg.register_component<bullethell::EnemyBullet>();
    reg.emplace_resource<bullethell::Stats>();

    // Fixed camera at the world origin, so (0,0) maps to screen center.
    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera);
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components2d::Camera2D>(camera).active = true;

    ecs::entity player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player);
    reg.emplace_component<ecs::Transform>(player).set_local_position({0.f, 250.f, 0.f});
    reg.emplace_component<components2d::Rect>(player, glm::vec2{16.f, 16.f}, renderer::Color::from_rgba8(0, 255, 255));
    reg.emplace_component<physics::Collider2D>(player).half_extents = {8.f, 8.f};
    reg.emplace_component<physics::Velocity>(player);

    ecs::entity stats_text = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(stats_text);
    reg.emplace_component<ecs::Transform>(stats_text).set_local_position({-300.f, -340.f, 0.f});
    auto &text = reg.emplace_component<components2d::Text>(stats_text);
    text.content = "Time: 0.0s   Kills: 0";
    text.size = 22.f;

    // register_asset<T>(Args&&...) is a .cpp-only template, explicitly
    // instantiated only for `const std::string&` — a raw string literal
    // deduces a different (never-instantiated) Args and fails to link, so
    // go through an actual const std::string. See DemoGame::on_init.
    renderer::AssetId archer_texture{0};
    auto store = reg.resource<assets::AssetStore>();
    if (store.is_valid()) {
        const std::string archer_path = "./games/BrittleArcher.png";
        archer_texture = store->register_asset<assets::TextureAsset>(archer_path);
    }

    reg.systems().add_system(std::make_unique<PlayerControlSystem>(player));
    reg.systems().add_system(std::make_unique<EnemySpawnSystem>(archer_texture));
    reg.systems().add_system(std::make_unique<EnemyAISystem>(player));
    reg.systems().add_system(std::make_unique<BulletCleanupSystem>());
    reg.systems().add_system(std::make_unique<StatsDisplaySystem>(stats_text));
    reg.systems().add_system(std::make_unique<RestartSystem>(player));
    auto bullet_hit_id = reg.systems().add_system(std::make_unique<PlayerBulletHitSystem>());
    auto player_hit_id = reg.systems().add_system(std::make_unique<PlayerHitSystem>(player));

    // Both read this frame's CollisionEvent — component-conflict layering
    // has no idea they need to run after CollisionSystem (events don't
    // feed it), so without this they'd land in an earlier layer and
    // always see a stale/empty queue. See DemoGame::on_init for the same
    // fix applied there.
    auto collision_id = reg.systems().find_system<CollisionSystem>();
    if (collision_id) {
        bullet_hit_id.depends_on(*collision_id);
        player_hit_id.depends_on(*collision_id);
    }
}
