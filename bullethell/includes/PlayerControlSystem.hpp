#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "game/Transform.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"

// Arrow keys move the player freely in the arena; holding Space fires
// PlayerBullet entities upward at a fixed rate. Does nothing once
// Stats::game_over is set.
class PlayerControlSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<input::ButtonInput<input::KeyCode>, bullethell::Stats>
> {
public:
    explicit PlayerControlSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    float _shoot_cooldown = 0.0f;
};
