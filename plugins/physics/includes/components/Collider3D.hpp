#pragma once

#include "physics/Mesh3D.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <utility>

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
        // A cylinder closed by two half spheres, along its local z:
        // standing up unless turned. For characters: it slides over edges
        // a box would catch on (with RigidBody3D::lock_rotation to stay up).
        Capsule,
        // Any closed surface, hollows included, for rays only: a hitbox.
        // shortcut: nothing collides with it; for a solid hollow thing, put
        // several boxes together.
        Mesh,
    };

    Shape shape = Shape::Box;
    glm::vec3 half_extents{16.0f, 16.0f, 16.0f};
    float radius = 16.0f;
    // Capsule: half of its whole height, round ends included. No less than
    // `radius`, which makes it a sphere.
    float half_height = 32.0f;
    glm::vec3 offset{0.0f};
    // Mesh only; `half_extents` is then the box around it.
    std::shared_ptr<Mesh3D const> mesh;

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

    static Collider3D capsule(float radius, float half_height)
    {
        Collider3D collider;
        collider.shape = Shape::Capsule;
        collider.radius = radius;
        collider.half_height = half_height;
        return collider;
    }

    // `mesh`: make_mesh's.
    static Collider3D hollow(std::shared_ptr<Mesh3D const> mesh)
    {
        Collider3D collider;
        collider.shape = Shape::Mesh;
        collider.half_extents = mesh ? mesh->half_extents() : glm::vec3(0.0f);
        collider.mesh = std::move(mesh);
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
