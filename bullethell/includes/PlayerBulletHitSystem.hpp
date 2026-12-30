#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/Declare.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "physics/Contact3DEvent.hpp"

// Reads this frame's physics::Contact3DEvent stream and, for any
// PlayerBullet touching a live Enemy, deletes the bullet, bumps the kill
// count, knocks the robot back along the shot and marks it Dying —
// moving its collider to channel::kDebris, so the corpse still lands on
// the floor but can't be hit again or hurt the player while
// EnemyDeathSystem plays it out. Must run after PhysicsSystem3D.
SYSTEM(PlayerBulletHitSystem,
    ecs::Components<ecs::RdComp<bullethell::PlayerBullet, bullethell::Enemy, bullethell::Dying>, ecs::RWComp<physics::Collider3D, physics::RigidBody3D>>,
    ecs::Resources<bullethell::Stats>,
    ecs::Events<physics::Contact3DEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
