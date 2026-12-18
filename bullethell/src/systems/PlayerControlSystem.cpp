#include "PlayerControlSystem.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "GameFlowSystem.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

void PlayerControlSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<GameFlowSystem>();
}

void PlayerControlSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto world = sys_con.resource<bullethell::World>();
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!world.is_valid() || !flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    ecs::entity const player = world->player;
    auto &transform = sys_con.get<ecs::Transform>(player);
    auto &body = sys_con.get<physics::RigidBody3D>(player);
    auto &player_input = sys_con.get<input::PlayerInput>(player);
    if (!transform || !body || !player_input)
        return;

    Vec3 const pos = transform->get_local_position();
    // Movement, jump and facing: shared with the remote players (see
    // NetPlayers.hpp).
    glm::vec2 const forward = bullethell::drive_player(*transform, *body, *player_input);
    glm::vec2 const aim_dir = forward;

    bool const firing = player_input->held(bullethell::controls::kFire);

    _shoot_cooldown -= dt;
    if (firing && _shoot_cooldown <= 0.0f) {
        _shoot_cooldown = bullethell::kFireInterval;
        bullethell::fire_player_bullet(command, pos, aim_dir);
    }
}
