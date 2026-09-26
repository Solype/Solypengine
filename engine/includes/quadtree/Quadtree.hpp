#pragma once

#include "ecs/Entity.hpp"
#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <utility>
#include <vector>

namespace physics {

struct AABB {
    glm::vec2 min;
    glm::vec2 max;

    bool contains(AABB const& other) const;
};

// A broad-phase spatial index over axis-aligned boxes. Kept as a
// persistent shared resource (see Core::register_native_resources)
// instead of a throwaway per-call local: node storage keeps its
// allocated capacity across frames — reset() reuses existing node slots
// when the tree's shape is similar to last frame's, and only grows when
// this frame genuinely needs more nodes than were ever allocated before.
//
// CollisionSystem is the one that rebuilds it every frame from that
// frame's collider bounds (reset(), then insert() for every collider);
// anything else that needs "what's near this box" can read the same
// index instead of computing its own. Movement runs before collision
// detection, so a system reading it mid-frame sees the PREVIOUS frame's
// snapshot, not this one — a one-frame-stale approximation, same
// tradeoff most broad-phase-reuse setups make.
//
// An item is stored at the smallest node whose bounds fully contain its
// box — never split across children — which is what makes for_each_pair's
// traversal (see the .tpp) complete without ever comparing two sibling
// subtrees directly: two boxes that each fit entirely inside disjoint
// child regions can never overlap in the first place.
class Quadtree {
public:
    // Drops every node's contents and resets to a single root covering
    // `bounds`, reusing already-allocated node slots instead of
    // deallocating them.
    void reset(AABB const& bounds);

    void insert(ecs::entity entity, AABB const& box);

    // Invokes callback(entity_a, entity_b) exactly once for every pair of
    // inserted items whose boxes could plausibly overlap — a safe
    // superset of actual overlaps, since this is only the broad phase;
    // callers still need their own narrow-phase test on top.
    template <typename Callback>
    void for_each_pair(Callback&& callback) const;

private:
    struct Node {
        AABB bounds{};
        std::vector<std::pair<ecs::entity, AABB>> items;
        std::array<int, 4> children{ -1, -1, -1, -1 };

        bool is_leaf() const { return children[0] == -1; }
    };

    int allocate_node(AABB const& bounds);
    void subdivide(int node_index);
    void insert(int node_index, ecs::entity entity, AABB const& box, int depth);

    template <typename Callback>
    void collect_pairs(int node_index, std::vector<ecs::entity> &ancestors, Callback&& callback) const;

    std::vector<Node> _nodes;
    int _active_node_count = 0;

    // Scratch space for for_each_pair()'s traversal, reused across calls
    // instead of allocating a fresh vector every time — mutable because
    // it's pure internal bookkeeping for a logically-const query, cleared
    // (not deallocated) before each traversal via clear(), same "keep the
    // capacity, drop the contents" idea as reset() above.
    mutable std::vector<ecs::entity> _ancestors_buffer;
};

}

#include "templates/Quadtree.tpp"
