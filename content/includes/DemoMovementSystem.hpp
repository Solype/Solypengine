#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "game/Transform.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"

class DemoMovementSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<input::ButtonInput<input::KeyCode>>
> {
public:
    DemoMovementSystem(ecs::entity parent, ecs::entity child1, ecs::entity child2);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _parent;
    ecs::entity _child1;
    ecs::entity _child2;
};
