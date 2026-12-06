#pragma once

#include "components/Transform.hpp"
#include <cstdint>

namespace bullethell {

// A piece of loose scenery (crate, ball) the physics pushes around.
// Remembers where the level put it, so a new run starts with it back in
// place (GameFlowSystem).
struct Prop {
    Vec3 home_position{0.0f};
};

// Component, replicated: what a loose piece looks like, so a client (which
// only receives its Transform) can draw it. `size`: a crate's edge, a
// ball's radius.
struct PropLook {
    enum class Kind : std::uint8_t { Crate, Ball, Screen };
    Kind kind = Kind::Crate;
    float size = 24.0f;
};

}
