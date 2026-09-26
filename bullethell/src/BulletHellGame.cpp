#include "BulletHellGame.hpp"
#include "Bullet.hpp"
#include "BulletCleanupSystem.hpp"
#include "CameraFollowSystem.hpp"
#include "Enemy.hpp"
#include "EnemyAISystem.hpp"
#include "EnemyLandingSystem.hpp"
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
#include "graphics/Color.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "graphics/WindowInfo.hpp"
#include "systems/CollisionSystem.hpp"
#include "systems/GravitySystem.hpp"
#include "components/Collider2D.hpp"
#include "components/Velocity.hpp"
#include <memory>

// ZQSD to move, mouse to aim, hold the left mouse button to fire. Enemies
// spawn from the top and steer straight for the player, firing aimed
// shots on their own timer; touching one (or its bullets) ends the run —
// press Enter to start over. Two scores: how long you survived, and how
// many enemies you killed along the way. The camera chases the player
// around an arena with no fixed bounds, rendered in 3D (see
// RaylibRenderSystem's gameplay-to-render mapping) — gameplay itself
// (movement, aiming, collision) stays exactly the 2D (x, y) math it
// always was, only the visuals and camera changed.
void BulletHellGame::on_init(ecs::registry& reg)
{
    reg.register_component<bullethell::Enemy>();
    reg.register_component<bullethell::PlayerBullet>();
    reg.register_component<bullethell::EnemyBullet>();
    reg.emplace_resource<bullethell::Stats>();

    // Mouse-look: the cursor stays confined to the window and only its
    // relative movement matters (turns the player/camera — see
    // PlayerControlSystem), so it's never drawn either.
    auto window_info = reg.resource<renderer::WindowInfo>();
    if (window_info.is_valid())
        window_info->cursor_mode = renderer::WindowInfo::CursorMode::Locked;

    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera);
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components3d::Camera>(camera).active = true;

    ecs::entity player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player);
    // World origin, not "near the bottom" like before — the camera
    // recenters on the player every frame now (CameraFollowSystem), so
    // an absolute offset from origin no longer means "low in the view."
    reg.emplace_component<ecs::Transform>(player).set_local_position({0.f, 0.f, 0.f});
    reg.emplace_component<components3d::Cuboid>(player, glm::vec3{16.f, 16.f, 16.f}, renderer::Color::from_rgba8(0, 255, 255));
    reg.emplace_component<physics::Collider2D>(player).half_extents = {8.f, 8.f};
    reg.emplace_component<physics::Velocity>(player);

    // A gun barrel sticking out of the player's front, parented to it: it
    // inherits the player's position AND rotation through
    // GlobalTransform's parent chain, so it always points where the player
    // aims — which is what makes the (otherwise symmetric) cube's facing
    // readable. Local -Y is the player's forward (see PlayerControlSystem);
    // z lifts it to mid-height of the 16-unit cube.
    ecs::entity barrel = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(barrel)._parent = player;
    reg.emplace_component<ecs::Transform>(barrel).set_local_position({0.f, -12.f, 5.f});
    reg.emplace_component<components3d::Cuboid>(barrel, glm::vec3{4.f, 4.f, 12.f}, renderer::Color::from_rgba8(230, 230, 230));

    // Fixed screen position, not parented to the camera: with a 3D world
    // camera active, RaylibRenderSystem's 2D pass (Text is the only part
    // of it still running) never applies a camera transform of its own,
    // so a plain screen-space Transform is already exactly "glued to the
    // screen" on its own, unlike the old 2D camera-parenting trick this
    // replaces.
    ecs::entity stats_text = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(stats_text);
    reg.emplace_component<ecs::Transform>(stats_text).set_local_position({20.f, 20.f, 0.f});
    auto &text = reg.emplace_component<components2d::Text>(stats_text);
    text.content = "Time: 0.0s   Kills: 0";
    text.size = 22.f;

    reg.systems().add_system(std::make_unique<PlayerControlSystem>(player));
    reg.systems().add_system(std::make_unique<EnemySpawnSystem>(player));
    auto landing_id = reg.systems().add_system(std::make_unique<EnemyLandingSystem>());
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

    // Same reason: it reads this frame's LandedEvent.
    auto gravity_id = reg.systems().find_system<GravitySystem>();
    if (gravity_id) {
        landing_id.depends_on(*gravity_id);
    }
}
