#pragma once

#include "components/Transform.hpp"

namespace bullethell {

// A piece of loose scenery (crate, ball) the physics pushes around.
// Remembers where the level put it, so a new run starts with it back in
// place (GameFlowSystem).
struct Prop {
    Vec3 home_position{0.0f};
};

}
