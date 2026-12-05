#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace physics {

// Axis-aligned bounding box, centered on the entity's own GlobalTransform
// position — like every other 2d component, no separate offset stored.
// Always reports overlaps via CollisionEvent; only pushes back/resolves
// on its own when the entity also carries a physics::RigidBody (and the
// other side of the pair does too).
struct Collider2D {
    glm::vec2 half_extents{16.0f, 16.0f};

    // Bitmask: two Collider2D only test against each other when
    // (a.channels & b.channels) != 0 — share at least one bit. Defaults to
    // every bit set, so anything that doesn't opt in still collides with
    // everything, same as before this existed.
    std::uint32_t channels{0xFFFFFFFFu};
};

}
