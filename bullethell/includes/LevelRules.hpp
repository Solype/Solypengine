#pragma once

#include "ecs/Declare.hpp"

namespace bullethell {

// On one object of a scene: what the game's code adds to it when it opens
// (BulletHellGame.cpp). A scene without one has the defaults.
COMPONENT(LevelRules) {
    // The stand with the arena's switches, left of the start (TerminalSystem).
    FIELD(bool, terminal, true)
    // Robots dropping in from the start, before anyone uses the terminal.
    FIELD(bool, robots, false)
    // The security camera, its monitor, and the sign over the pyramid.
    FIELD(bool, security_camera, false)
    // A dungeon to the south (DungeonSystem).
    FIELD(bool, dungeon, false)
};

}
