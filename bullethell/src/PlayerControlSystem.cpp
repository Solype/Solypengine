#include "PlayerControlSystem.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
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

PlayerControlSystem::PlayerControlSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerControlSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    auto &transform = sys_con.get<ecs::Transform>(_player);
    auto &body = sys_con.get<physics::RigidBody3D>(_player);
    auto &player_input = sys_con.get<input::PlayerInput>(_player);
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
        _shoot_cooldown = 0.15f;

        // TransformSystem recomputes GlobalTransform from this Transform
        // every frame — the GlobalTransform{} here is just a placeholder.
        ecs::Transform bullet_transform;
        // From the barrel's tip (see BulletHellGame's barrel entity), not
        // the player's center, at the player's own height (it may be
        // mid-jump).
        constexpr float kMuzzleDistance = 18.0f;
        bullet_transform.set_local_position({
            pos.x + forward.x * kMuzzleDistance,
            pos.y + forward.y * kMuzzleDistance,
            pos.z + bullethell::kBulletHeight
        });

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::PlayerBullet{},
            components3d::Sphere3D{ 4.0f, renderer::Color::White },
            // Small and quick: doesn't hide markers nor block picking.
            components3d::NotOccluding{},
            bullethell::bullet_collider(bullethell::channel::kPlayerShots),
            bullethell::bullet_body(glm::vec3{ aim_dir, 0.0f }, 500.0f)
        );
    }
}
