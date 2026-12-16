#pragma once

#include "ecs/Declarations.hpp"
#include "ecs/Registry.hpp"
#include <string>
#include <vector>

// Contract every plugin library in ./plugins must implement and expose
// through an extern "C" starter() factory, like a game (GameInterface.hpp).
//
// A plugin is known by its file's bare name: libstats.so (libstats.dll)
// is "stats", which is also its CMake target name (see
// plugins/CMakeLists.txt). Core loads every plugin it finds, before the
// game, and calls on_init in dependency order: each plugin after the ones
// it lists in `dependencies`. A plugin whose dependency is missing, failed,
// or part of a cycle is not initialized.
//
// Using another plugin's code (its types, its functions) also takes
// linking against it: `DEPENDS` in solypengine_add_plugin. That only
// links, it doesn't order on_init: list the same names here too.
struct PluginInterface
{
    virtual ~PluginInterface() = default;

    // Bare names of the plugins this one needs initialized first.
    std::vector<std::string> dependencies;

    // Called once, after native components/resources/systems and the
    // plugins in `dependencies` are registered, before the game's on_init. What ecs/Declare.hpp's macros
    // declare is registered around it, see GameInterface::on_init.
    virtual void on_init(ecs::registry& reg) = 0;
};
