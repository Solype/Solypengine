#pragma once

#include "ecs/Declarations.hpp"
#include "ecs/Registry.hpp"
#include <string>
#include <vector>

// Contract every game library must implement and expose through an
// extern "C" starter() factory — mirrors RendererEntryPoint.hpp on the
// renderer side.
struct GameInterface
{
    virtual ~GameInterface() = default;

    std::string name;

    // Bare names of the plugins (./plugins, see PluginInterface.hpp) the
    // game needs: it isn't started if one of them wasn't initialized.
    std::vector<std::string> plugins;

    // Called once, after native components/resources/systems are
    // registered and before the main loop starts. Register the game's own
    // components, systems and initial entities here. Those declared with
    // ecs/Declare.hpp's macros take care of themselves: the components are
    // registered just before this, the systems added just after.
    virtual void on_init(ecs::registry& reg) = 0;
};
