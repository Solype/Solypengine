#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "physics/CollisionEvent.hpp"

// Reads this frame's CollisionEvent stream (same one PlayerHitSystem
// reads) and, for any pair that's a PlayerBullet touching an Enemy,
// deletes both and bumps the kill count. Must run after CollisionSystem —
// see DemoGame's find_system<CollisionSystem>()/depends_on() precedent,
// wired the same way for this game in BulletHellGame::on_init.
class PlayerBulletHitSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::PlayerBullet, bullethell::Enemy>,
    ecs::Resources<bullethell::Stats>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
