#pragma once

#include "ecs/Entity.hpp"
#include <glm/glm.hpp>

namespace physics {

// Emitted by PhysicsSystem3D, once per frame for each pair of Collider3D
// entities touching (or overlapping, for triggers) during that frame.
struct Contact3DEvent {
    ecs::entity entity_a;
    ecs::entity entity_b;
    // From a toward b, gameplay space.
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    glm::vec3 point{0.0f};
    // Largest normal impulse the contact applied in one step (mass *
    // velocity change) — how hard they hit. 0 for triggers.
    float impulse = 0.0f;
    // At least one side is a trigger: nothing was pushed.
    bool trigger = false;
};

}
