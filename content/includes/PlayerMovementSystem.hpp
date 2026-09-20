#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"
#include "components/Velocity.hpp"

// Sets one entity's Velocity from the arrow keys — reads the aggregated
// held-key state (input::ButtonInput<KeyCode>), not raw key events, since
// movement wants "is it down right now", not individual press/release
// edges. The engine's native MovementSystem is what actually moves it.
class PlayerMovementSystem : public ecs::BaseSystem<
    ecs::Components<physics::Velocity>,
    ecs::Resources<input::ButtonInput<input::KeyCode>>
> {
public:
    explicit PlayerMovementSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
