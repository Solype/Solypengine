#include "BulletHellGame.hpp"
#include "Bullet.hpp"
#include "BulletCleanupSystem.hpp"
#include "CameraFollowSystem.hpp"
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
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "components/components2d.hpp"
#include "systems/CollisionSystem.hpp"
#include "components/Collider2D.hpp"
#include "components/Velocity.hpp"
#include <memory>

// ZQSD to move, mouse to aim, hold the left mouse button to fire. Enemies
// spawn from the top and steer straight for the player, firing aimed
// shots on their own timer; touching one (or its bullets) ends the run —
// press Enter to start over. Two scores: how long you survived, and how
// many enemies you killed along the way. The camera follows the player
// around an arena with no fixed bounds; a background sits far behind
// everything (high Transform z — see RaylibRenderSystem's parallax) so
// moving around actually shows some depth.
void BulletHellGame::on_init(ecs::registry& reg)
{
    reg.register_component<bullethell::Enemy>();
    reg.register_component<bullethell::PlayerBullet>();
    reg.register_component<bullethell::EnemyBullet>();
    reg.emplace_resource<bullethell::Stats>();

    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera);
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components2d::Camera2D>(camera).active = true;

    ecs::entity player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player);
    // World origin, not "near the bottom" like before — the camera
    // recenters on the player every frame now (CameraFollowSystem), so
    // an absolute offset from origin no longer means "low in the view."
    reg.emplace_component<ecs::Transform>(player).set_local_position({0.f, 0.f, 0.f});
    reg.emplace_component<components2d::Rect>(player, glm::vec2{16.f, 16.f}, renderer::Color::from_rgba8(0, 255, 255));
    reg.emplace_component<physics::Collider2D>(player).half_extents = {8.f, 8.f};
    reg.emplace_component<physics::Velocity>(player);

    // A far-away backdrop — z=4 (see RaylibRenderSystem's parallax) means
    // it drifts at only 1/(1+4) = 20% of the camera's own movement, the
    // classic "distant background barely moves" look. Sits at a fixed
    // world position (not parented to the camera — that would move it in
    // perfect lockstep and cancel the parallax out entirely). The image
    // is 3840x2160, scaled down to exactly 1280x720 (the default window
    // size) when seen undistorted.
    ecs::entity background = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(background);
    auto &bg_transform = reg.emplace_component<ecs::Transform>(background);
    bg_transform.set_local_position({0.f, 0.f, 4.f});
    bg_transform.set_local_scale({1280.f / 3840.f, 1280.f / 3840.f, 1.f});
    auto &bg_sprite = reg.emplace_component<components2d::Sprite>(background);
    bg_sprite.origin = { 1920.f, 1080.f };
    auto store = reg.resource<assets::AssetStore>();
    if (store.is_valid()) {
        const std::string background_path = "./games/Background.jpg";
        bg_sprite.texture = store->register_asset<assets::TextureAsset>(background_path);
    }

    // Parented to the camera, so its local position is relative to
    // whatever the camera is currently looking at instead of a fixed
    // world spot — otherwise it would drift off along with everything
    // else once the camera starts following the player.
    ecs::entity stats_text = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(stats_text)._parent = camera;
    reg.emplace_component<ecs::Transform>(stats_text).set_local_position({-300.f, -340.f, 0.f});
    auto &text = reg.emplace_component<components2d::Text>(stats_text);
    text.content = "Time: 0.0s   Kills: 0";
    text.size = 22.f;

    reg.systems().add_system(std::make_unique<PlayerControlSystem>(player));
    // Just the path — EnemySpawnSystem resolves it lazily (LazyAsset,
    // resolved and cached the first time it's actually needed), so
    // nothing here has to pre-load it or keep track of the id.
    reg.systems().add_system(std::make_unique<EnemySpawnSystem>(player, "./games/BrittleArcher.png"));
    reg.systems().add_system(std::make_unique<EnemyAISystem>(player));
    reg.systems().add_system(std::make_unique<BulletCleanupSystem>(player));
    reg.systems().add_system(std::make_unique<CameraFollowSystem>(player, camera));
    reg.systems().add_system(std::make_unique<StatsDisplaySystem>(stats_text));
    reg.systems().add_system(std::make_unique<RestartSystem>(player));
    auto bullet_hit_id = reg.systems().add_system(std::make_unique<PlayerBulletHitSystem>());
    // PlayerHitSystem (ends the run on player/enemy or player/bullet
    // contact) temporarily not registered: with no way to lose, enemies
    // and bullets keep piling up instead of the run getting cut short,
    // which is the point for stress-testing collision/movement with a lot
    // of live entities. Re-add it to restore the normal game-over.

    // Reads this frame's CollisionEvent — component-conflict layering has
    // no idea it needs to run after CollisionSystem (events don't feed
    // it), so without this it'd land in an earlier layer and always see a
    // stale/empty queue. See DemoGame::on_init for the same fix applied
    // there.
    auto collision_id = reg.systems().find_system<CollisionSystem>();
    if (collision_id) {
        bullet_hit_id.depends_on(*collision_id);
    }
}
