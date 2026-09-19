#pragma once

#include <glm/glm.hpp>

namespace physics {

// Axis-aligned bounding box, centered on the entity's own GlobalTransform
// position — like every other 2d component, no separate offset stored.
// Overlap detection only, no physical response (no resolution/pushback).
struct Collider2D {
    glm::vec2 half_extents{16.0f, 16.0f};
};

}
