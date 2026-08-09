#pragma once

#include "ecs/SystemAccessor.hpp"
#include "ecs/BaseSystem.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"

class TransformSystem: public ecs::BaseSystem<ecs::GlobalTransform, ecs::Transform>
{
public:
    void execute(float deltatime, ecs::SystemAccessor<ecs::GlobalTransform, ecs::Transform>) override;
};
