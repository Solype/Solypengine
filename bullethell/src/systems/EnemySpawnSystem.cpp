#include "EnemySpawnSystem.hpp"
#include "Collision.hpp"
#include "Enemy.hpp"
#include "NetPlayers.hpp"
#include "PlayerHitSystem.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include <cmath>
#include <numbers>
#include <vector>

namespace {
// Altitude enemies are dropped from: high enough to start above the
// chase camera's view (~1s of fall under the default gravity), so what
// the player sees first is the shadow growing on the ground.
constexpr float kSpawnHeight = 450.0f;
// Landing ring around the player: far enough not to land right on top of
// them, close enough that the drop happens where the camera can see it.
constexpr float kMinSpawnRadius = 120.0f;
constexpr float kMaxSpawnRadius = 380.0f;
}

void EnemySpawnSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(bullethell::simulates_world).after<PlayerHitSystem>();
}

void EnemySpawnSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto world = sys_con.resource<bullethell::World>();
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!world.is_valid() || !flow.is_valid() || !flow->world_running())
        return;

    // Around one of the players, picked at random. Nobody there: nothing
    // drops (a request waits).
    std::vector<Vec3> const players = bullethell::live_player_positions(sys_con);
    if (players.empty())
        return;

    // On the timer, while the terminal has robots dropping in. Switched
    // on, the first one comes right away.
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    if (controls.is_valid() && !controls->auto_spawn) {
        _spawn_timer = 0.0f;
        return;
    }
    _spawn_timer -= dt;
    if (_spawn_timer > 0.0f)
        return;

    std::uniform_real_distribution<float> interval_dist(1.0f, 1.6f);
    std::uniform_real_distribution<float> angle_dist(0.0f, 2.0f * std::numbers::pi_v<float>);
    std::uniform_real_distribution<float> radius_dist(kMinSpawnRadius, kMaxSpawnRadius);
    _spawn_timer = interval_dist(_rng);
    std::uniform_int_distribution<std::size_t> player_dist(0, players.size() - 1);
    Vec3 const player_pos = players[player_dist(_rng)];

    float const angle = angle_dist(_rng);
    float const radius = radius_dist(_rng);

    glm::vec2 const landing{ player_pos.x + std::cos(angle) * radius, player_pos.y + std::sin(angle) * radius };

    // On a wall of the dungeon: another try next tick.
    if (auto dungeon = sys_con.resource<bullethell::Dungeon>(); dungeon.is_valid()
        && bullethell::blocked_by_dungeon(dungeon->layout, landing, bullethell::robot::kHalfExtents.x)) {
        _spawn_timer = 0.0f;
        return;
    }

    ecs::Transform transform;
    transform.set_local_position({ landing.x, landing.y, kSpawnHeight });

    components3d::MeshRenderer mesh;
    mesh.model = world->robot_model;
    mesh.rotation = bullethell::robot::kRotation;
    mesh.scale = bullethell::robot::kScale;

    // Played once while falling, ending on its landing pose.
    components3d::SkeletalAnimation anim;
    anim.clip = bullethell::robot::kClipJump;
    anim.looping = false;

    // A real body from the start: it falls under the physics' gravity,
    // lands on whatever is below (floor, a crate, a pillar — or the
    // player), and EnemyLandingSystem wakes it up on touchdown. Upright
    // for good (lock_rotation: the AI turns it), frictionless so a pack
    // slides around each other instead of sticking.
    physics::Collider3D collider = physics::Collider3D::box(bullethell::robot::kHalfExtents);
    collider.offset = { 0.0f, 0.0f, bullethell::robot::kHalfExtents.z };
    collider.friction = 0.0f;
    collider.channels = bullethell::channel::kSolid | bullethell::channel::kPlayerShots;

    physics::RigidBody3D body;
    body.lock_rotation = true;
    body.can_sleep = false;

    command.create_entity(
        ecs::GlobalTransform{},
        transform,
        bullethell::Enemy{},
        collider,
        body,
        mesh,
        anim,
        // A marker over its head on the HUD, see DiegeticSystem.
        bullethell::enemy_marker_text(),
        bullethell::enemy_marker_anchor()
    );
}
