#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "ecs/Declare.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include "physics/Contact3DEvent.hpp"

// Reads this frame's physics::Contact3DEvent stream: touching a live
// Enemy's body (walking into one, or one landing on you) or an
// EnemyBullet costs a player one Health point (the bullet is used up),
// followed by kInvulnerabilityDuration of immunity during which the
// player's cube blinks. Every simulated player takes hits (online, the
// server's: everyone's). Reaching 0 ends the run solo (GameFlow ->
// GameOver); online, that player starts again at its spawn point, healed.
// Must run after PhysicsSystem3D (see PlayerBulletHitSystem's note).
SYSTEM(PlayerHitSystem,
    ecs::Components<ecs::RdComp<bullethell::Enemy, bullethell::Dying, bullethell::EnemyBullet, bullethell::PlayerAvatar, net::Owner>,
        ecs::RWComp<bullethell::Health, components3d::Cuboid, physics::RigidBody3D, ecs::Transform>>,
    ecs::Resources<bullethell::GameFlow>,
    ecs::Events<physics::Contact3DEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
