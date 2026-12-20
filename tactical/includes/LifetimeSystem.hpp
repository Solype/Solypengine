#pragma once

#include "Components.hpp"

// Removes what had its time (debris, marks, flashes).
SYSTEM(LifetimeSystem, ecs::Components<tactical::Lifetime>)
{
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
