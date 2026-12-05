#pragma once

#include "ecs/Entity.hpp"

namespace physics {

// Emitted once per frame for each pair of Collider2D entities whose AABBs
// overlap. Meant to flow through ecs::Event<CollisionEvent>, same as
// input events — read it, don't poll for overlaps yourself.
struct CollisionEvent {
    ecs::entity entity_a;
    ecs::entity entity_b;
};

}
