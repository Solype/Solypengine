#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"

// Once Stats::game_over is set, pressing Enter wipes every Enemy/
// PlayerBullet/EnemyBullet, puts the player back at its start position
// and color, and resets Stats — a fresh run without restarting the
// process.
class RestartSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, components2d::Rect, bullethell::Enemy, bullethell::PlayerBullet, bullethell::EnemyBullet>,
    ecs::Resources<bullethell::Stats, input::ButtonInput<input::KeyCode>>
> {
public:
    explicit RestartSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
