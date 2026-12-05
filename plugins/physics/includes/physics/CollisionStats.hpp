#pragma once

#include <cstddef>

namespace physics {

// Last frame's collision workload, written by CollisionSystem — for debug
// overlays/profiling. candidate_pairs is what the broad phase handed to
// the narrow phase; collisions is how many of those actually overlapped
// (i.e. how many CollisionEvents were published).
struct CollisionStats {
    std::size_t candidate_pairs = 0;
    std::size_t collisions = 0;
};

}
