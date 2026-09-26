#pragma once

#include "ecs/Entity.hpp"

namespace physics {

// Emitted by GravitySystem the frame an Airborne entity touches the
// ground. Its Airborne component is removed at the end of that same
// frame (deferred, through Command).
struct LandedEvent {
    ecs::entity entity;
};

}
