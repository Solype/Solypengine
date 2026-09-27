#include "EnemySpawnSystem.hpp"
#include "Enemy.hpp"
#include "ecs/Command.hpp"
#include "components/Airborne.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include "components/Velocity.hpp"
#include <cmath>
#include <numbers>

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

EnemySpawnSystem::EnemySpawnSystem(ecs::entity player, renderer::AssetId robot_model)
    : _player(player), _robot_model(robot_model)
{
}

void EnemySpawnSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    _spawn_timer -= dt;
    if (_spawn_timer > 0.0f)
        return;

    auto &player_transform = sys_con.get<ecs::Transform>(_player);
    if (!player_transform)
        return;
    Vec3 player_pos = player_transform->get_local_position();

    std::uniform_real_distribution<float> interval_dist(1.0f, 1.6f);
    std::uniform_real_distribution<float> angle_dist(0.0f, 2.0f * std::numbers::pi_v<float>);
    std::uniform_real_distribution<float> radius_dist(kMinSpawnRadius, kMaxSpawnRadius);
    _spawn_timer = interval_dist(_rng);

    float const angle = angle_dist(_rng);
    float const radius = radius_dist(_rng);

    ecs::Transform transform;
    transform.set_local_position({
        player_pos.x + std::cos(angle) * radius,
        player_pos.y + std::sin(angle) * radius,
        kSpawnHeight
    });

    components3d::MeshRenderer mesh;
    mesh.model = _robot_model;
    mesh.rotation = bullethell::robot::kRotation;
    mesh.scale = bullethell::robot::kScale;

    // Played once while falling, ending on its landing pose.
    components3d::SkeletalAnimation anim;
    anim.clip = bullethell::robot::kClipJump;
    anim.looping = false;

    // No Collider2D/RigidBody yet: collision is planar, so an enemy still
    // in the air would otherwise be hittable (and hit the player) while
    // visibly far overhead. EnemyLandingSystem adds them on touchdown;
    // EnemyAISystem leaves it alone (no chasing/shooting) until then.
    command.create_entity(
        ecs::GlobalTransform{},
        transform,
        bullethell::Enemy{},
        physics::Velocity{},
        physics::Airborne{},
        mesh,
        anim
    );
}
