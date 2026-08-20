#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"

class TransformSystem: public ecs::BaseSystem<ecs::GlobalTransform, ecs::Transform>
{
public:
    void execute(float deltatime, Accessor, ecs::Command &command) override;
};
