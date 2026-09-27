#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "graphics/components3d.hpp"
#include "physics/CollisionEvent.hpp"

// Reads this frame's CollisionEvent stream: touching an Enemy's body or
// an EnemyBullet costs the player one Health point (the bullet is used
// up), followed by kInvulnerabilityDuration of immunity during which the
// player cube blinks. Reaching 0 ends the run (GameFlow -> GameOver).
// Must run after CollisionSystem (see PlayerBulletHitSystem's note).
class PlayerHitSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::Health, components3d::Cuboid, bullethell::Enemy, bullethell::Dying, bullethell::EnemyBullet>,
    ecs::Resources<bullethell::GameFlow>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    explicit PlayerHitSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
