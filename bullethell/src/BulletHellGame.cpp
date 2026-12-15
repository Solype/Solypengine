#include "BulletHellGame.hpp"
#include "Bullet.hpp"
#include "BulletCleanupSystem.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "CameraFollowSystem.hpp"
#include "DebugOverlaySystem.hpp"
#include "DiegeticSystem.hpp"
#include "Enemy.hpp"
#include "EnemyAISystem.hpp"
#include "EnemyDeathSystem.hpp"
#include "EnemyLandingSystem.hpp"
#include "EnemySpawnSystem.hpp"
#include "GameFlow.hpp"
#include "GameFlowSystem.hpp"
#include "Health.hpp"
#include "HudSystem.hpp"
#include "NetPlayers.hpp"
#include "NetWorld.hpp"
#include "PlayerBulletHitSystem.hpp"
#include "PlayerControlSystem.hpp"
#include "PlayerHitSystem.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Entity.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include "graphics/Environment.hpp"
#include "graphics/WindowInfo.hpp"
#include "net/Network.hpp"
#include "net/NetworkSystems.hpp"
#include "net/Replication.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

// A third-person arena shooter: mouse to turn, ZQSD to move relative to
// where you face, hold the left mouse button to fire. Enemies — animated
// robots — drop from the sky around you and close in, firing on their own
// timer; every hit
// costs a health point, and the run ends at zero. Escape pauses. Two
// scores: how long you survived, and how many enemies you killed.
//
// Rendered in 3D (see RaylibRenderSystem's gameplay-to-render mapping,
// gameplay space has z up) and simulated by the engine's 3D physics:
// robots fall from the sky and land on whatever is below, everyone
// bumps into each other and into the scenery, crates and balls get
// shoved by shots and bodies, stacks topple. Space jumps. Starts on the
// main menu; see GameFlowSystem for the menu -> playing <-> paused ->
// game over flow.
namespace {
// Night sky — also the fog's color, so the floor melts into it at the
// horizon instead of stopping at a hard line.
renderer::Color const kSky = renderer::Color::from_rgba8(14, 18, 30);

// Something to play around: a pyramid of crates straight ahead of the
// start, a few loose crates and balls, and stone pillars to take cover
// behind. Loose pieces start asleep (settled where they're put) and are
// put back on every new run (bullethell::Prop). `loose_props`: false on a
// client, whose crates and balls are the server's (see NetWorld.hpp).
void create_scenery(ecs::registry &reg, renderer::AssetId feed, bool loose_props)
{
    renderer::Color const wood = renderer::Color::from_rgba8(150, 105, 62);
    renderer::Color const stone = renderer::Color::from_rgba8(112, 118, 134);
    renderer::Color const rubber = renderer::Color::from_rgba8(235, 120, 40);

    // Cuboid::size is (width, height, depth) in render axes: gameplay
    // (x, z, y).
    auto crate = [&](Vec3 position) {
        constexpr float kHalf = 12.0f;
        ecs::entity e = reg.create_entity();
        reg.emplace_component<ecs::GlobalTransform>(e);
        reg.emplace_component<ecs::Transform>(e).set_local_position(position);
        reg.emplace_component<components3d::Cuboid>(e, glm::vec3{ 2 * kHalf }, wood, 0.2f);
        auto &collider = reg.emplace_component<physics::Collider3D>(e, physics::Collider3D::box(glm::vec3{ kHalf }));
        collider.offset = { 0.f, 0.f, kHalf };
        collider.friction = 0.6f;
        collider.channels = bullethell::channel::kScenery;
        auto &body = reg.emplace_component<physics::RigidBody3D>(e);
        body.mass = 2.f;
        body.asleep = true;
        reg.emplace_component<bullethell::Prop>(e, position);
        reg.emplace_component<bullethell::PropLook>(e, bullethell::PropLook::Kind::Crate, 2 * kHalf);
        return e;
    };

    auto ball = [&](Vec3 position, float radius) {
        ecs::entity e = reg.create_entity();
        reg.emplace_component<ecs::GlobalTransform>(e);
        reg.emplace_component<ecs::Transform>(e).set_local_position(position);
        reg.emplace_component<components3d::Sphere3D>(e, radius, rubber, 1.5f);
        auto &collider = reg.emplace_component<physics::Collider3D>(e, physics::Collider3D::sphere(radius));
        collider.offset = { 0.f, 0.f, radius };
        collider.friction = 0.7f;
        collider.restitution = 0.45f;
        collider.channels = bullethell::channel::kScenery;
        auto &body = reg.emplace_component<physics::RigidBody3D>(e);
        body.mass = 1.5f;
        body.asleep = true;
        reg.emplace_component<bullethell::Prop>(e, position);
        reg.emplace_component<bullethell::PropLook>(e, bullethell::PropLook::Kind::Ball, radius);
    };

    // No RigidBody3D: static, nothing moves them.
    auto pillar = [&](Vec3 position) {
        glm::vec3 const half{ 18.f, 18.f, 70.f };
        ecs::entity e = reg.create_entity();
        reg.emplace_component<ecs::GlobalTransform>(e);
        reg.emplace_component<ecs::Transform>(e).set_local_position(position);
        reg.emplace_component<components3d::Cuboid>(e, glm::vec3{ 2 * half.x, 2 * half.z, 2 * half.y }, stone, 0.3f);
        auto &collider = reg.emplace_component<physics::Collider3D>(e, physics::Collider3D::box(half));
        collider.offset = { 0.f, 0.f, half.z };
        collider.channels = bullethell::channel::kScenery;
    };

    // 4-3-2-1 pyramid, 220 units ahead of the start (forward is -y).
    constexpr float kSpacing = 25.f;
    for (int layer = 0; loose_props && layer < 4; ++layer) {
        for (int i = 0; i < 4 - layer; ++i) {
            ecs::entity const e = crate({ (i - (3 - layer) * 0.5f) * kSpacing, -220.f, layer * 24.f });
            // The top one is a crate TV: the security camera's feed
            // (see DiegeticSystem) on all six faces.
            if (layer == 3) {
                reg.emplace_component<components3d::Material>(e).texture = feed;
                reg.get_components<bullethell::PropLook>()[e]->kind = bullethell::PropLook::Kind::Screen;
            }
        }
    }

    if (loose_props) {
        crate({ 150.f, -60.f, 0.f });
        crate({ 176.f, -60.f, 0.f });
        crate({ 163.f, -60.f, 24.f });
        crate({ -170.f, 40.f, 0.f });
        crate({ -60.f, 150.f, 0.f });

        ball({ 90.f, 120.f, 0.f }, 14.f);
        ball({ -130.f, -170.f, 0.f }, 10.f);
        ball({ 240.f, -200.f, 0.f }, 18.f);
    }

    pillar({ -210.f, -110.f, 0.f });
    pillar({ 230.f, 90.f, 0.f });
    pillar({ -320.f, 290.f, 0.f });
    pillar({ 330.f, -330.f, 0.f });
}
}

// For tools like the editor (registry::describe_component).
static void describe_components(ecs::registry& reg)
{
    using namespace bullethell;

    reg.describe_component<Enemy>()
        .field("shoot_timer", &Enemy::shoot_timer).step(0.01f)
        .field("landed", &Enemy::landed);
    reg.describe_component<Dying>()
        .field("remaining", &Dying::remaining).step(0.01f)
        .read_only("started", &Dying::started);
    reg.describe_component<PlayerBullet>();
    reg.describe_component<EnemyBullet>();
    reg.describe_component<Health>()
        .field("current", &Health::current).range(0.0f, 1000.0f)
        .field("max", &Health::max).range(1.0f, 1000.0f)
        .field("invulnerable_timer", &Health::invulnerable_timer).step(0.01f);
    reg.describe_component<Prop>()
        .field("home_position", &Prop::home_position);
    reg.describe_component<PropLook>()
        .enumeration("kind", &PropLook::kind, { "Crate", "Ball", "Screen" })
        .field("size", &PropLook::size);
    reg.describe_component<ArenaState>()
        .read_only("survived_time", &ArenaState::survived_time)
        .read_only("kills", &ArenaState::kills)
        .read_only("night", &ArenaState::night)
        .read_only("auto_spawn", &ArenaState::auto_spawn);
    reg.describe_component<Gun>()
        .field("cooldown", &Gun::cooldown).step(0.01f);
    reg.describe_component<PlayerAvatar>();
    reg.describe_component<AvatarDressed>();
    reg.describe_component<AvatarPart>()
        .read_only("avatar", &AvatarPart::avatar);
}

void BulletHellGame::on_init(ecs::registry& reg)
{
    reg.register_component<bullethell::Enemy>();
    reg.register_component<bullethell::Dying>();
    reg.register_component<bullethell::PlayerBullet>();
    reg.register_component<bullethell::EnemyBullet>();
    reg.register_component<bullethell::Health>();
    reg.register_component<bullethell::Prop>();
    reg.register_component<bullethell::PropLook>();
    reg.register_component<bullethell::ArenaState>();
    reg.register_component<bullethell::Gun>();
    reg.emplace_resource<bullethell::Stats>();
    auto &flow = reg.emplace_resource<bullethell::GameFlow>();

    // Online (--server / --connect, see NetPlayers.hpp and NetWorld.hpp):
    // the server simulates the world and everyone's player, the clients
    // draw its copies and send their inputs.
    reg.register_component<bullethell::PlayerAvatar>();
    reg.register_component<bullethell::AvatarDressed>();
    reg.register_component<bullethell::AvatarPart>();
    describe_components(reg);
    net::Mode mode = net::Mode::Offline;
    if (auto network = reg.resource<net::Network>(); network.is_valid())
        mode = network->mode();
    bool headless = false;
    if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
        headless = state->headless;
    bool const online = mode != net::Mode::Offline;
    bool const client = mode == net::Mode::Client;
    flow.online = online;
    std::printf("bullethell: started %s\n", mode == net::Mode::Server ? "as the server" : client ? "as a client" : "offline");
    std::fflush(stdout);
    if (online)
        bullethell::register_replication(reg.emplace_resource<net::Replication>());
    // Online, straight into the game: hosting or joining was asked for
    // (on the command line, or from the menu, which reloads the game),
    // and a dedicated server has nobody to press "Jouer".
    if (online)
        flow.phase = bullethell::Phase::Playing;
    // This machine's player has a body only where it is simulated: solo
    // and on a windowed server (the host). A client's follows the server;
    // a dedicated server's would be an invisible obstacle for the others.
    bool const local_body = mode == net::Mode::Offline || (mode == net::Mode::Server && !headless);

    float screen_width = 1280.0f;
    float screen_height = 720.0f;
    if (auto window_info = reg.resource<renderer::WindowInfo>(); window_info.is_valid()) {
        // Escape is the pause key here, not "close the window".
        window_info->close_on_escape = false;
        // Night sky, so the lit floor reads against it.
        window_info->clear_color = kSky;
        screen_width = static_cast<float>(window_info->width);
        screen_height = static_cast<float>(window_info->height);
    }

    ecs::entity player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player);
    reg.emplace_component<ecs::Transform>(player).set_local_position({0.f, 0.f, 0.f});
    reg.emplace_component<components3d::Cuboid>(player, glm::vec3{16.f, 16.f, 16.f}, bullethell::kPlayerColor);
    // A physics body the size of the cube (its origin is its bottom face,
    // hence the offset): heavier than a crate so it can shove them,
    // upright for good (the mouse turns it), frictionless so it doesn't
    // catch on what it brushes past.
    if (local_body) {
        auto &player_collider = reg.emplace_component<physics::Collider3D>(player, physics::Collider3D::box({ 8.f, 8.f, 8.f }));
        player_collider.offset = { 0.f, 0.f, 8.f };
        player_collider.friction = 0.f;
        player_collider.channels = bullethell::channel::kSolid | bullethell::channel::kEnemyShots;
        auto &player_body = reg.emplace_component<physics::RigidBody3D>(player);
        player_body.mass = 3.f;
        player_body.lock_rotation = true;
        player_body.can_sleep = false;
    }
    reg.emplace_component<bullethell::Health>(player);
    // A player like the remote ones, with its barrel already (below).
    reg.emplace_component<bullethell::PlayerAvatar>(player);
    reg.emplace_component<bullethell::AvatarDressed>(player);
    if (mode == net::Mode::Server && !headless) {
        // The host plays too: everyone sees it.
        reg.emplace_component<net::Owner>(player);
        reg.emplace_component<net::Replicated>(player);
    } else if (mode == net::Mode::Client) {
        // Stands for the player the server gives us, and sends its input.
        reg.emplace_component<net::LocalAvatar>(player);
    }
    // What the player asks for each tick, read by PlayerControlSystem;
    // the bindings make the engine fill it from this machine's keyboard
    // and mouse.
    auto &player_input = reg.emplace_component<input::PlayerInput>(player);
    player_input.axes[bullethell::controls::kYawAxis] = bullethell::controls::kStartYaw;
    player_input.axes[bullethell::controls::kPitchAxis] = bullethell::controls::kStartPitch;
    reg.emplace_component<input::InputBindings>(player, bullethell::controls::bindings());

    // The camera rides on the player: as its child it takes the player's
    // position and facing through the transform hierarchy, in the same
    // TransformSystem pass as the player itself — copying them over in a
    // later system would leave the camera one tick behind, a visible jolt
    // whenever the player starts or stops. The renderer then sits behind
    // and above that point (Camera::distance, pitch).
    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera)._parent = player;
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components3d::Camera>(camera).active = true;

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

    // Registered now rather than on the first spawn, so they're loaded by
    // the time the first enemy drops (assets load on the next Graphics
    // phase). The dissolve effect for dying robots is only a fragment
    // stage: the engine's vertex stage keeps the robot skinned.
    // BULLETHELL_SHADER_DIR is the source tree in Debug builds (hot
    // reload), ./games/shaders otherwise.
    renderer::AssetId robot_model{0};
    renderer::AssetId dissolve_shader{0};
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid()) {
        robot_model = store->register_asset<assets::ModelAsset>(bullethell::robot::kModelPath);
        dissolve_shader = store->register_asset<assets::ShaderAsset>(std::string(), std::string(BULLETHELL_SHADER_DIR "/dissolve.fs"));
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
    // ...and physically endless too: a half-space everything stands on.
    reg.emplace_component<physics::Collider3D>(ground, physics::Collider3D::plane()).channels
        = bullethell::channel::kSolid | bullethell::channel::kDebris;

    // Before the scenery: the pyramid's top crate shows its camera feed.
    DiegeticSystem::Entities const diegetic = DiegeticSystem::create_entities(reg);
    TerminalSystem::Entities const terminal = TerminalSystem::create_entities(reg);
    create_scenery(reg, diegetic.feed, !client);

    // The run's scores and night, as the clients see them.
    if (mode == net::Mode::Server) {
        ecs::entity const arena = reg.create_entity();
        reg.emplace_component<bullethell::ArenaState>(arena);
        reg.emplace_component<net::Replicated>(arena);
    }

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

    // A flashlight: a spot parented to the player, aimed forward and down.
    // Its direction is in the player's own space (local -Y is forward), so
    // it sweeps with every turn.
    ecs::entity flashlight = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(flashlight)._parent = player;
    // Held high and tipped down enough to land ~90 units ahead: a light
    // grazing the floor barely lights it (Lambert: brightness follows the
    // angle it hits at), which is what a lower, flatter beam looked like.
    reg.emplace_component<ecs::Transform>(flashlight).set_local_position({ 0.f, -8.f, 30.f });
    auto &torch = reg.emplace_component<components3d::Light>(flashlight);
    torch.type = components3d::Light::Type::Spot;
    torch.color = renderer::Color::from_rgba8(255, 244, 214);
    torch.intensity = 2.5f;
    torch.direction = { 0.f, -1.f, -0.35f };
    torch.range = 420.f;
    torch.inner_angle = 18.f;
    torch.outer_angle = 30.f;

    // Real shadows from the sun, fog into the sky, glossy highlights.
    if (auto environment = reg.resource<renderer::Environment>(); environment.is_valid()) {
        environment->fog = true;
        environment->fog_color = kSky;
        environment->fog_start = 350.f;
        environment->fog_end = 1100.f;
        environment->shadows = true;
        environment->shadow_area = 900.f;
        environment->specular_strength = 0.3f;
        environment->shininess = 24.f;
    }

    HudSystem::Entities const hud = HudSystem::create_entities(reg, screen_width, screen_height);
    ecs::entity const debug_text = DebugOverlaySystem::create_entity(reg, screen_width);

    auto &systems = reg.systems();
    systems.add_system(std::make_unique<GameFlowSystem>(player, client));
    systems.add_system(std::make_unique<MenuPointerSystem>());
    systems.add_system(std::make_unique<PlayerControlSystem>(player));
    systems.add_system(std::make_unique<EnemyDeathSystem>(dissolve_shader, !client));
    systems.add_system(std::make_unique<CameraFollowSystem>(player, camera));
    systems.add_system(std::make_unique<HudSystem>(player, hud));
    systems.add_system(std::make_unique<DebugOverlaySystem>(debug_text));
    systems.add_system(std::make_unique<bullethell::AvatarVisualSystem>());
    systems.add_system(std::make_unique<DiegeticSystem>(diegetic));
    systems.add_system(std::make_unique<TerminalSystem>(terminal, player));
    systems.add_system(std::make_unique<bullethell::NightLightSystem>(sun, ambient));
    auto player_hit_id = systems.add_system(std::make_unique<PlayerHitSystem>());

    // The world is simulated solo and on the server; a client only draws
    // what the server sends (NetWorld.hpp).
    std::vector<ecs::SystemManager::SystemId> after_physics { player_hit_id };
    if (!client) {
        systems.add_system(std::make_unique<EnemySpawnSystem>(robot_model));
        systems.add_system(std::make_unique<EnemyAISystem>());
        after_physics.push_back(systems.add_system(std::make_unique<EnemyLandingSystem>()));
        after_physics.push_back(systems.add_system(std::make_unique<BulletCleanupSystem>()));
        after_physics.push_back(systems.add_system(std::make_unique<PlayerBulletHitSystem>()));
    }

    // The connections, inputs and terminal requests of this tick, read by
    // NetworkReceiveSystem.
    std::vector<ecs::SystemManager::SystemId> after_receive;
    if (mode == net::Mode::Server) {
        after_receive.push_back(systems.add_system(std::make_unique<bullethell::NetPlayerSpawnSystem>()));
        after_receive.push_back(systems.add_system(std::make_unique<bullethell::RemotePlayerControlSystem>()));
        after_receive.push_back(systems.add_system(std::make_unique<bullethell::TerminalRequestSystem>()));
        systems.add_system(std::make_unique<bullethell::ReplicateWorldSystem>());
    } else if (client) {
        // After this frame's snapshot: what it created gets drawn at once.
        auto visual_id = systems.add_system(std::make_unique<bullethell::WorldVisualSystem>(robot_model, diegetic.feed));
        if (auto replication_id = systems.find_system<net::ReplicationSystem>())
            visual_id.depends_on(*replication_id);
    }
    if (auto receive_id = systems.find_system<net::NetworkReceiveSystem>())
        for (auto &id : after_receive)
            id.depends_on(*receive_id);
    // All read what this frame's physics step produced (Contact3DEvent,
    // LandedEvent) — events don't feed the scheduler's component-conflict
    // layering, so without this they could run before it and always see
    // a stale/empty queue.
    // The connections and inputs of this tick, read by NetworkReceiveSystem.
    if (auto physics_id = systems.find_system<PhysicsSystem3D>())
        for (auto &id : after_physics)
            id.depends_on(*physics_id);
}
