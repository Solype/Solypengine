#include "BulletHellGame.hpp"
#include "Bullet.hpp"
#include "BulletCleanupSystem.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "CameraFollowSystem.hpp"
#include "DebugOverlaySystem.hpp"
#include "Descriptions.hpp"
#include "DiegeticSystem.hpp"
#include "EmbeddedScenes.hpp"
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
#include "scene/Scene.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include <algorithm>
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

// The floor, the sun and its fill light, and something to play around: a
// pyramid of crates straight ahead of the start (its top one shows the
// security camera's feed), loose crates and balls, stone pillars to take
// cover behind. All of it is scenes/arena.json, made to be changed in the
// editor (F1); GameFlowSystem puts the loose pieces (bullethell::Prop)
// back where it says on every new run.
//
// `loose_props`: false on a client, whose crates and balls are the
// server's (see NetWorld.hpp).
void create_arena(ecs::registry &reg, bool loose_props)
{
    auto &scene = reg.emplace_resource<ecs::Scene>();
    std::string error;
    bool loaded = false;

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // Stopped in the editor: the level as it was being edited, saved or not.
    scene.path = BULLETHELL_SCENE_FILE;
    loaded = scene.resume(reg);
    // The file itself: saving in the editor is enough to find it changed at
    // the next launch or reload.
    if (!loaded && BULLETHELL_SCENE_FROM_FILE && !scene.path.empty()) {
        loaded = scene.load(scene.path, error);
        if (!loaded) {
            std::fprintf(stderr, "bullethell: scene %s: %s\nbullethell: using the one built in, saving is off\n",
                scene.path.c_str(), error.c_str());
            // Not over a file that couldn't be read: it may only have a typo.
            scene.path.clear();
        }
    }
    if (!BULLETHELL_SCENE_FROM_FILE)
        scene.saved_note = "rebuild to play with it";
#endif
    if (!loaded && !scene.parse(bullethell::embedded_scenes::arena_json, error))
        std::fprintf(stderr, "bullethell: built-in scene: %s\n", error.c_str());

    auto const wanted = [loose_props](std::vector<std::string> const &components) {
        return loose_props || std::find(components.begin(), components.end(), "bullethell::Prop") == components.end();
    };
    for (std::string const &problem : scene.instantiate(reg, wanted))
        std::fprintf(stderr, "bullethell: scene: %s\n", problem.c_str());
}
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
    bullethell::describe_components(reg);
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

    DiegeticSystem::Entities const diegetic = DiegeticSystem::create_entities(reg);
    TerminalSystem::Entities const terminal = TerminalSystem::create_entities(reg);
    create_arena(reg, !client);

    // The run's scores and night, as the clients see them.
    if (mode == net::Mode::Server) {
        ecs::entity const arena = reg.create_entity();
        reg.emplace_component<bullethell::ArenaState>(arena);
        reg.emplace_component<net::Replicated>(arena);
    }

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
    systems.add_system(std::make_unique<bullethell::NightLightSystem>());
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
