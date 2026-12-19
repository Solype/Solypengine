#include "BulletHellGame.hpp"
#include "ArenaControls.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "Dungeon.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "LevelRules.hpp"
#include "NetPlayers.hpp"
#include "NetWorld.hpp"
#include "Stats.hpp"
#include "World.hpp"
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
#include "net/Replication.hpp"
#include "scenes/Scenes.hpp"
#include "ui/Values.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include <algorithm>
#include <cstdio>
#include <optional>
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
// main menu, a scene of its own, which offers the others as levels; see
// GameFlowSystem for the menu -> playing <-> paused -> game over flow.
namespace {
// Night sky — also the fog's color, so the floor melts into it at the
// horizon instead of stopping at a hard line.
renderer::Color const kSky = renderer::Color::from_rgba8(14, 18, 30);

// This machine's player, as it starts. A client's is the server's, only its
// view is turned back.
void reset_player(ecs::registry &reg, bullethell::World const& world)
{
    ecs::entity const player = world.player;
    auto &player_input = *reg.get_components<input::PlayerInput>()[player];
    player_input.axes[bullethell::controls::kYawAxis] = bullethell::controls::kStartYaw;
    player_input.axes[bullethell::controls::kPitchAxis] = bullethell::controls::kStartPitch;
    if (world.client)
        return;

    // Facing the start yaw: no rotation (see PlayerControlSystem's
    // yaw-to-rotation mapping).
    auto &transform = *reg.get_components<ecs::Transform>()[player];
    transform.teleport({ 0.0f, 0.0f, 0.0f });
    transform.set_local_rotation(Quat{ 1.0f, 0.0f, 0.0f, 0.0f });
    if (auto &bodies = reg.get_components<physics::RigidBody3D>(); bodies.contains(player))
        bodies[player]->linear_velocity = glm::vec3{ 0.0f };
    auto &health = *reg.get_components<bullethell::Health>()[player];
    health.current = health.max;
    health.invulnerable_timer = 0.0f;
}

// A scene just opened (scenes::Settings::opened), from its file in
// bullethell/scenes/, made to be changed in the editor: what was there
// before is gone, but for what on_init made. The rest of it is made here, as
// its LevelRules say, and a run starts.
void scene_opened(ecs::registry &reg, std::string const& name)
{
    // A screen over the one that is open.
    if (name != reg.resource<scenes::Scenes>()->current())
        return;
    auto &world = *reg.resource<bullethell::World>().operator->().operator->();
    bullethell::LevelRules rules;
    auto &all_rules = reg.get_components<bullethell::LevelRules>();
    for (std::size_t const index : all_rules.used_indices())
        rules = *all_rules[index];

    // Opened over again, the terminal's switches stay as they were, and so
    // does the dungeon.
    if (name != world.scene) {
        bullethell::ArenaControls controls;
        controls.auto_spawn = rules.robots;
        // A client's is the server's.
        if (rules.dungeon && !world.client)
            controls.dungeon_seed = bullethell::random_dungeon_seed();
        *reg.resource<bullethell::ArenaControls>().operator->().operator->() = controls;
    }
    world.scene = name;
    // The lights are new ones, and the dungeon's walls are gone.
    *reg.resource<bullethell::DayLight>().operator->().operator->() = {};
    *reg.resource<bullethell::Dungeon>().operator->().operator->() = {};

    world.diegetic.reset();
    if (rules.security_camera)
        world.diegetic = bullethell::create_diegetic(reg);
    world.terminal.reset();
    if (rules.terminal)
        world.terminal = bullethell::create_terminal(reg);

    reset_player(reg, world);
    if (!world.client)
        *reg.resource<bullethell::Stats>().operator->().operator->() = {};
    auto flow = reg.resource<bullethell::GameFlow>();
    flow->screens.clear();
    if (flow->next_phase) {
        flow->phase = *flow->next_phase;
        flow->next_phase.reset();
    }
}
}

void BulletHellGame::on_init(ecs::registry& reg)
{
    reg.emplace_resource<bullethell::Stats>();
    auto &flow = reg.emplace_resource<bullethell::GameFlow>();

    // Online (--server / --connect, see NetPlayers.hpp and NetWorld.hpp):
    // the server simulates the world and everyone's player, the clients
    // draw its copies and send their inputs.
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

    if (auto window_info = reg.resource<renderer::WindowInfo>(); window_info.is_valid()) {
        // Escape is the pause key here, not "close the window".
        window_info->close_on_escape = false;
        // Night sky, so the lit floor reads against it.
        window_info->clear_color = kSky;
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
    // Set by CameraFollowSystem.
    reg.emplace_component<ecs::DrawnRotation>(player).enabled = false;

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

    // Typed on the Join screen, and kept when the game is reloaded.
    if (auto values = reg.resource<ui::Values>(); values.is_valid() && !values->has("address"))
        values->set("address", "127.0.0.1");

    reg.emplace_resource<bullethell::ArenaControls>();
    reg.emplace_resource<bullethell::DayLight>();
    reg.emplace_resource<bullethell::Dungeon>();
    // Where the systems find all this. They add themselves (SYSTEM,
    // ecs/Declare.hpp), one per file of src/systems/.
    reg.emplace_resource<bullethell::World>(bullethell::World{
        .player = player,
        .camera = camera,
        .client = client,
        .robot_model = robot_model,
        .dissolve_shader = dissolve_shader,
        .scene = {},
        .diegetic = std::nullopt,
        .terminal = std::nullopt,
    });

    // All that is above stays from one scene to the next.
    for (std::size_t id = 0; id < reg.entity_id_limit(); ++id)
        if (reg.is_entity_valid(reg.entity_from_index(id)))
            reg.emplace_component<scenes::Persistent>(reg.entity_from_index(id));
    reg.emplace_resource<scenes::Settings>(scenes::Settings{
        .directory = BULLETHELL_SCENE_DIR,
        // A client's crates and balls are the server's (see NetWorld.hpp).
        .accept = [client](std::vector<std::string> const &components) {
            return !client || std::ranges::find(components, "bullethell::Prop") == components.end();
        },
        .opened = scene_opened,
    });
    auto scenes = reg.resource<scenes::Scenes>();
    if (online) {
        // The same one for everybody.
        scenes->open(bullethell::kFirstLevel);
        scenes->apply(reg);
    } else {
        scenes->begin(reg, bullethell::kMenuScene, bullethell::kFirstLevel);
    }
}
