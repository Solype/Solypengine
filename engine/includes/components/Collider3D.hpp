#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace physics {

// A 3D collision shape, in gameplay space (x, y ground, z up), centered on
// the entity's Transform position plus `offset` (in the entity's own
// rotated space — e.g. a character whose origin is at its feet gets
// offset.z = half its height). Sizes are world units: Transform scale is
// NOT applied.
//
// On its own (no physics::RigidBody3D) the entity is static scenery:
// others collide with it, it never moves. Add a RigidBody3D to make it
// move. Simulated by PhysicsSystem3D; only root entities (no parent) are
// supported, since it reads and writes Transform as world space.
struct Collider3D {
    enum class Shape {
        Box,
        Sphere,
        // Infinite ground: everything below the plane through the entity's
        // position, facing its local +Z, is solid. Static only.
        Plane,
    };

    Shape shape = Shape::Box;
    glm::vec3 half_extents{16.0f, 16.0f, 16.0f};
    float radius = 16.0f;
    glm::vec3 offset{0.0f};

    // Combined per contact as sqrt(a * b) for friction, max(a, b) for
    // restitution (0 = no bounce, 1 = bounces back at full speed).
    float friction = 0.5f;
    float restitution = 0.0f;

    // Same meaning as Collider2D::channels: two colliders only interact
    // if they share at least one bit.
    std::uint32_t channels{0xFFFFFFFFu};

    // Reports contacts (physics::Contact3DEvent, trigger = true) but never
    // pushes anything — pickups, damage zones, bullets.
    bool is_trigger = false;

    static Collider3D box(glm::vec3 half_extents)
    {
        Collider3D collider;
        collider.half_extents = half_extents;
        return collider;
    }

    static Collider3D sphere(float radius)
    {
        Collider3D collider;
        collider.shape = Shape::Sphere;
        collider.radius = radius;
        return collider;
    }

    static Collider3D plane()
    {
        Collider3D collider;
        collider.shape = Shape::Plane;
        return collider;
    }
};

}
