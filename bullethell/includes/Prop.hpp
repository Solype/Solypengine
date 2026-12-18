#pragma once

#include "ecs/Declare.hpp"
#include <cstdint>

namespace bullethell {

// A piece of loose scenery (crate, ball) the physics pushes around. A new
// run starts with it back where the scene puts it (GameFlowSystem).
COMPONENT(Prop) {};

// On the walls of the dungeon, and its sign (DungeonSystem).
COMPONENT(DungeonPiece) {};

// Component, replicated: what a loose piece looks like, so a client (which
// only receives its Transform) can draw it. `size`: a crate's edge, a
// ball's radius.
COMPONENT(PropLook) {
    enum class Kind : std::uint8_t { Crate, Ball, Screen };
    ENUM_FIELD(Kind, kind, Kind::Crate, "Crate", "Ball", "Screen")
    FIELD(float, size, 24.0f)
};

}
