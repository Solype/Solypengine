#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "components/Collider2D.hpp"
#include "components/RigidBody.hpp"
#include "physics/CollisionEvent.hpp"

// Reads this frame's CollisionEvent stream (same one PlayerHitSystem
// reads) and, for any pair that's a PlayerBullet touching a live Enemy,
// deletes the bullet, bumps the kill count, and marks the enemy Dying —
// stripping its collider so the corpse can't be hit again or hurt the
// player while EnemyDeathSystem plays it out. Must run after CollisionSystem —
// see DemoGame's find_system<CollisionSystem>()/depends_on() precedent,
// wired the same way for this game in BulletHellGame::on_init.
class PlayerBulletHitSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::PlayerBullet, bullethell::Enemy, bullethell::Dying, physics::Collider2D, physics::RigidBody>,
    ecs::Resources<bullethell::Stats>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
