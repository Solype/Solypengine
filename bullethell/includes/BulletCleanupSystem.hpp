#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "ecs/Declare.hpp"
#include "ecs/Entity.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "physics/Contact3DEvent.hpp"
#include "physics/PhysicsWorld3D.hpp"

// Ends bullets that won't hit anyone: any bullet (player's or enemies')
// that drifts too far from every player — otherwise they'd accumulate
// forever — and any that strikes scenery (a pillar, a crate). A struck
// crate or ball is shoved along the shot, from the point it was hit, so
// it slides, spins or topples over (physics::PhysicsWorld3D::
// apply_impulse). Hits on robots and on players are
// PlayerBulletHitSystem's and PlayerHitSystem's. Frozen entirely while the
// world isn't running (see world_running). Must run after PhysicsSystem3D.
SYSTEM(BulletCleanupSystem,
    ecs::Components<ecs::RdComp<ecs::Transform, bullethell::PlayerBullet, bullethell::EnemyBullet, bullethell::Enemy, physics::RigidBody3D, bullethell::PlayerAvatar,
        bullethell::Health>,
        ecs::RWComp<>>,
    ecs::Resources<bullethell::GameFlow, physics::PhysicsWorld3D>,
    ecs::Events<physics::Contact3DEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
