#pragma once

#include <cstdint>

namespace bullethell {

// A piece of loose scenery (crate, ball) the physics pushes around. A new
// run starts with it back where the scene puts it (GameFlowSystem).
struct Prop {};

// Component, replicated: what a loose piece looks like, so a client (which
// only receives its Transform) can draw it. `size`: a crate's edge, a
// ball's radius.
struct PropLook {
    enum class Kind : std::uint8_t { Crate, Ball, Screen };
    Kind kind = Kind::Crate;
    float size = 24.0f;
};

}
