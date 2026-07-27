#pragma once

#include "ecs/ISystem.hpp"
#include "ecs/SystemContext.hpp"

class TransformSystem: public ecs::ISystem
{
    void run(float deltatime, ecs::SystemContext &) override;
};
