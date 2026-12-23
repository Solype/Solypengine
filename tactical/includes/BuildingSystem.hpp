#pragma once

#include "Level.hpp"

// Shows the building, and makes it solid: the chunks changed are put together
// again (Building::boxes), a box each entity.
SYSTEM(BuildingSystem, ecs::Components<tactical::Mark, tactical::Lamp>, ecs::Resources<tactical::Level>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
