#pragma once

#include <glm/glm.hpp>

// Exact contact generation between two 3D shapes — the "narrow phase" of
// PhysicsWorld3D, kept free of any ECS or solver state so each function
// can be tested on its own (see engine/tests/physics3d_tests.cpp).
//
// Every function fills a Manifold whose normal points from the FIRST shape
// toward the SECOND, and returns false (leaving it untouched) when they
// don't touch.
namespace physics::narrowphase {

struct ContactPoint {
    glm::vec3 position{0.0f};
    // How far the shapes overlap along the normal at this point (> 0).
    float depth = 0.0f;
};

struct Manifold {
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    int count = 0;
    ContactPoint points[4];
};

// An oriented box: center, rotation (its columns are the box's own unit
// axes in world space) and half its size along each of them.
struct Box {
    glm::vec3 center{0.0f};
    glm::mat3 axes{1.0f};
    glm::vec3 half_extents{0.5f};
};

struct Sphere {
    glm::vec3 center{0.0f};
    float radius = 0.5f;
};

// Every point within `radius` of a segment: the one through `center`,
// `half_segment` long on each side along `axis` (unit length).
struct Capsule {
    glm::vec3 center{0.0f};
    glm::vec3 axis{0.0f, 0.0f, 1.0f};
    float half_segment = 0.5f;
    float radius = 0.5f;
};

// An infinite half-space: everything below the plane dot(normal, p) ==
// offset is solid.
struct HalfSpace {
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    float offset = 0.0f;
};

bool sphere_sphere(Sphere const& a, Sphere const& b, Manifold &out);
bool sphere_box(Sphere const& a, Box const& b, Manifold &out);
// Separating-axis test over the 15 candidate axes; a face contact is
// clipped against the reference face (up to 4 points), an edge-edge one
// gives the single closest point between the two edges.
bool box_box(Box const& a, Box const& b, Manifold &out);
bool sphere_half_space(Sphere const& a, HalfSpace const& b, Manifold &out);
bool box_half_space(Box const& a, HalfSpace const& b, Manifold &out);
bool sphere_capsule(Sphere const& a, Capsule const& b, Manifold &out);
// Lying along each other, or along a face: 2 points, for it to rest there
// without rocking. 1 otherwise.
bool capsule_capsule(Capsule const& a, Capsule const& b, Manifold &out);
bool capsule_box(Capsule const& a, Box const& b, Manifold &out);
bool capsule_half_space(Capsule const& a, HalfSpace const& b, Manifold &out);

}
