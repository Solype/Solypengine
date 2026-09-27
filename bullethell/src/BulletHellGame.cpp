#include "BulletHellGame.hpp"
#include "Bullet.hpp"
#include "BulletCleanupSystem.hpp"
#include "CameraFollowSystem.hpp"
#include "DebugOverlaySystem.hpp"
#include "Enemy.hpp"
#include "EnemyAISystem.hpp"
#include "EnemyDeathSystem.hpp"
#include "EnemyLandingSystem.hpp"
#include "EnemySpawnSystem.hpp"
#include "GameFlow.hpp"
#include "GameFlowSystem.hpp"
#include "Health.hpp"
#include "HudSystem.hpp"
#include "PlayerBulletHitSystem.hpp"
#include "PlayerControlSystem.hpp"
#include "PlayerHitSystem.hpp"
#include "Stats.hpp"
#include "ecs/Entity.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include "graphics/WindowInfo.hpp"
#include "systems/CollisionSystem.hpp"
#include "systems/GravitySystem.hpp"
#include "components/Collider2D.hpp"
#include "components/Velocity.hpp"
#include <memory>
#include <string>

// A third-person arena shooter: mouse to turn, ZQSD to move relative to
// where you face, hold the left mouse button to fire. Enemies — animated
// robots — drop from the sky around you and close in, firing on their own
// timer; every hit
// costs a health point, and the run ends at zero. Escape pauses. Two
// scores: how long you survived, and how many enemies you killed.
//
// Rendered in 3D (see RaylibRenderSystem's gameplay-to-render mapping),
// but gameplay — movement, aiming, collision — is plain 2D (x, y) math,
// with Transform z as altitude for falling. Starts on the main menu; see
// GameFlowSystem for the menu -> playing <-> paused -> game over flow.
void BulletHellGame::on_init(ecs::registry& reg)
{
    reg.register_component<bullethell::Enemy>();
    reg.register_component<bullethell::Dying>();
    reg.register_component<bullethell::PlayerBullet>();
    reg.register_component<bullethell::EnemyBullet>();
    reg.register_component<bullethell::Health>();
    reg.emplace_resource<bullethell::Stats>();
    reg.emplace_resource<bullethell::GameFlow>();

    float screen_width = 1280.0f;
    float screen_height = 720.0f;
    if (auto window_info = reg.resource<renderer::WindowInfo>(); window_info.is_valid()) {
        // Escape is the pause key here, not "close the window".
        window_info->close_on_escape = false;
        // Night sky, so the lit floor reads against it.
        window_info->clear_color = renderer::Color::from_rgba8(14, 18, 30);
        screen_width = static_cast<float>(window_info->width);
        screen_height = static_cast<float>(window_info->height);
    }

    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera);
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components3d::Camera>(camera).active = true;

    ecs::entity player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player);
    reg.emplace_component<ecs::Transform>(player).set_local_position({0.f, 0.f, 0.f});
    reg.emplace_component<components3d::Cuboid>(player, glm::vec3{16.f, 16.f, 16.f}, bullethell::kPlayerColor);
    reg.emplace_component<physics::Collider2D>(player).half_extents = {8.f, 8.f};
    reg.emplace_component<physics::Velocity>(player);
    reg.emplace_component<bullethell::Health>(player);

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

    // Registered now rather than on the first spawn, so it's loaded by the
    // time the first enemy drops (assets load on the next Graphics phase).
    // Kept in a named string: register_asset is only instantiated for
    // const std::string& (see AssetStore.cpp).
    renderer::AssetId robot_model{0};
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid()) {
        std::string const robot_path = bullethell::robot::kModelPath;
        robot_model = store->register_asset<assets::ModelAsset>(robot_path);
    }

    // --- Scene: floor and lights ---
    // An endless checkerboard floor: recentered under the camera every
    // frame (Plane::infinite), tiles fixed in the world, so running in any
    // direction never reaches an edge and the ground visibly scrolls by.
    ecs::entity ground = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(ground);
    reg.emplace_component<ecs::Transform>(ground);
    auto &floor = reg.emplace_component<components3d::Plane>(ground);
    floor.size = { 4000.f, 4000.f };
    floor.color = renderer::Color::from_rgba8(58, 62, 74);
    floor.checker_color = renderer::Color::from_rgba8(72, 77, 92);
    floor.tile_size = 40.f;
    floor.infinite = true;

    // Cool fill light so faces turned away from the sun aren't black...
    ecs::entity ambient = reg.create_entity();
    auto &ambient_light = reg.emplace_component<components3d::Light>(ambient);
    ambient_light.type = components3d::Light::Type::Ambient;
    ambient_light.color = renderer::Color::from_rgba8(140, 155, 200);
    ambient_light.intensity = 0.45f;

    // ...and a warm sun coming down at an angle.
    ecs::entity sun = reg.create_entity();
    auto &sun_light = reg.emplace_component<components3d::Light>(sun);
    sun_light.type = components3d::Light::Type::Directional;
    sun_light.color = renderer::Color::from_rgba8(255, 236, 205);
    sun_light.intensity = 0.8f;
    sun_light.direction = { 0.5f, 0.3f, -1.f };

    // A glow carried by the player — a point light parented to it, so the
    // floor and nearby robots light up cyan wherever it goes.
    ecs::entity player_glow = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player_glow)._parent = player;
    reg.emplace_component<ecs::Transform>(player_glow).set_local_position({ 0.f, 0.f, 30.f });
    auto &glow = reg.emplace_component<components3d::Light>(player_glow);
    glow.type = components3d::Light::Type::Point;
    glow.color = bullethell::kPlayerColor;
    glow.intensity = 1.2f;
    glow.range = 180.f;

    HudSystem::Entities const hud = HudSystem::create_entities(reg, screen_width, screen_height);
    ecs::entity const debug_text = DebugOverlaySystem::create_entity(reg, screen_width);

    reg.systems().add_system(std::make_unique<GameFlowSystem>(player));
    reg.systems().add_system(std::make_unique<PlayerControlSystem>(player));
    reg.systems().add_system(std::make_unique<EnemySpawnSystem>(player, robot_model));
    auto landing_id = reg.systems().add_system(std::make_unique<EnemyLandingSystem>());
    reg.systems().add_system(std::make_unique<EnemyAISystem>(player));
    reg.systems().add_system(std::make_unique<EnemyDeathSystem>());
    reg.systems().add_system(std::make_unique<BulletCleanupSystem>(player));
    reg.systems().add_system(std::make_unique<CameraFollowSystem>(player, camera));
    reg.systems().add_system(std::make_unique<HudSystem>(player, hud));
    reg.systems().add_system(std::make_unique<DebugOverlaySystem>(debug_text));
    auto bullet_hit_id = reg.systems().add_system(std::make_unique<PlayerBulletHitSystem>());
    auto player_hit_id = reg.systems().add_system(std::make_unique<PlayerHitSystem>(player));

    // Both read this frame's CollisionEvent — component-conflict layering
    // has no idea they need to run after CollisionSystem (events don't
    // feed it), so without this they'd land in an earlier layer and always
    // see a stale/empty queue. See DemoGame::on_init for the same fix
    // applied there.
    if (auto collision_id = reg.systems().find_system<CollisionSystem>()) {
        bullet_hit_id.depends_on(*collision_id);
        player_hit_id.depends_on(*collision_id);
    }

    // Same reason: it reads this frame's LandedEvent.
    if (auto gravity_id = reg.systems().find_system<GravitySystem>()) {
        landing_id.depends_on(*gravity_id);
    }
}
