#pragma once

#include "ecs/Registry.hpp"
#include <string>

// Contract every game library must implement and expose through an
// extern "C" starter() factory — mirrors RendererEntryPoint.hpp on the
// renderer side.
struct GameInterface
{
    virtual ~GameInterface() = default;

    std::string name;

    // Called once, after native components/resources/systems are
    // registered and before the main loop starts. Register the game's own
    // components, systems and initial entities here.
    virtual void on_init(ecs::registry& reg) = 0;
};
