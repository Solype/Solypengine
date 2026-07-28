#pragma once

#include "ecs/ISystem.hpp"
#include "ecs/SystemContext.hpp"

class TransformSystem: public ecs::ISystem
{
    public:
    void run(float deltatime, ecs::SystemContext &) override;
};
