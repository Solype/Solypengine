#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "physics/Contact3DEvent.hpp"
#include "physics/PhysicsWorld3D.hpp"

// Ends bullets that won't hit anyone: any bullet (player's or enemies')
// that drifts too far from the player — otherwise they'd accumulate
// forever — and any that strikes scenery (a pillar, a crate). A struck
// crate or ball is shoved along the shot, from the point it was hit, so
// it slides, spins or topples over (physics::PhysicsWorld3D::
// apply_impulse). Hits on robots and on the player are
// PlayerBulletHitSystem's and PlayerHitSystem's. Frozen entirely outside
// GameFlow's Playing phase. Must run after PhysicsSystem3D.
class BulletCleanupSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::PlayerBullet, bullethell::EnemyBullet, bullethell::Enemy, physics::RigidBody3D>,
    ecs::Resources<bullethell::GameFlow, physics::PhysicsWorld3D>,
    ecs::Events<physics::Contact3DEvent>
> {
public:
    explicit BulletCleanupSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
