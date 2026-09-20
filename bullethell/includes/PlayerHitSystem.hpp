#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Event.hpp"
#include "graphics/components2d.hpp"
#include "physics/CollisionEvent.hpp"
#include "physics/Velocity.hpp"

// Reads this frame's CollisionEvent stream: if the player touched an
// Enemy's body or an EnemyBullet, the run ends — sets Stats::game_over,
// greys out the player square, and zeroes every entity's Velocity in one
// pass (the engine's native MovementSystem doesn't know about game_over,
// so nothing else would stop mid-flight bullets/pursuing enemies from
// still drifting after death). Must run after CollisionSystem (see
// PlayerBulletHitSystem's note).
class PlayerHitSystem : public ecs::BaseSystem<
    ecs::Components<components2d::Rect, bullethell::Enemy, bullethell::EnemyBullet, physics::Velocity>,
    ecs::Resources<bullethell::Stats>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    explicit PlayerHitSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
