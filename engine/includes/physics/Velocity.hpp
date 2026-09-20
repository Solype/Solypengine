#pragma once

#include <glm/glm.hpp>

namespace physics {

// Units per second, in the same 2D space Transform's local position lives
// in. Set it from any system that decides how an entity should move
// (input, AI, "fire and forget" on spawn); MovementSystem is the one
// place that actually integrates it into Transform every frame — nothing
// else should call Transform::set_local_position for plain translation.
struct Velocity {
    glm::vec2 value{0.0f, 0.0f};
};

}
