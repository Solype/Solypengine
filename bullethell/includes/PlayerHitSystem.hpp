#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Event.hpp"
#include "graphics/components2d.hpp"
#include "physics/CollisionEvent.hpp"

// Reads this frame's CollisionEvent stream: if the player touched an
// Enemy's body or an EnemyBullet, the run ends — sets Stats::game_over
// and greys out the player square. Must run after CollisionSystem (see
// PlayerBulletHitSystem's note).
class PlayerHitSystem : public ecs::BaseSystem<
    ecs::Components<components2d::Rect, bullethell::Enemy, bullethell::EnemyBullet>,
    ecs::Resources<bullethell::Stats>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    explicit PlayerHitSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
