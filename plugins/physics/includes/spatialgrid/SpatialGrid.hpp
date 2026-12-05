#pragma once

#include "ecs/Entity.hpp"
#include "physics/AABB.hpp"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace physics {

// A sparse uniform-grid broad phase. Replaced an earlier Quadtree, which
// hit a structural floor for scenes where a lot of same-sized items end up
// packed within a few of their own diameters of each other (e.g. this
// engine's enemies all converging on a stationary player): once a region
// shrinks below an item's own size, an item straddling the split can't be
// pushed into a child and stays at the parent, and enough same-sized items
// piling up that way turned the old collect_pairs's per-node O(k^2) test
// into the actual bottleneck. Profiled live at 701 entities converging on
// a point: the Quadtree (even after kMaxDepth/centroid-split tuning) still
// produced 82,208 candidate pairs for only 3,513 real overlaps — a 23x gap
// that more depth or a better split point couldn't close, because the
// problem wasn't the split point, it's that many items are genuinely too
// close together for ANY hierarchical adaptive split to separate.
//
// A uniform grid sidesteps this: cell size is picked once per frame from
// the actual data (see reset()), so a cell always holds roughly "how many
// items actually fit in one item-diameter square", independent of how
// tightly everything is packed overall — candidates stay close to the true
// neighbor count whether the scene is sparse or a fully-packed swarm.
//
// Sparse (hash map keyed by cell coordinate, not a dense 2D array): cells
// are only created where something is actually inserted, so widely
// scattered entities (e.g. bullets that traveled far from the cluster)
// cost nothing extra — same "pay only for what's occupied" property the
// old Quadtree had, just via a flat structure instead of a hierarchy.
//
// Safe superset, caller does its own narrow phase, for both queries below.
class SpatialGrid {
public:
    // Clears every cell (reusing already-allocated bucket vectors' storage,
    // not deallocating them — same "keep capacity, drop contents" idea any
    // frame-rebuilt broad phase wants) and picks this frame's cell size from
    // `max_item_diameter`: the largest width/height any single box inserted
    // this frame will have (callers already compute this — e.g.
    // MovementSystem already visits every box to build them). Cells are
    // sized at 1.5x that, floored at 8 units, so same-cell-or-immediate-
    // neighbor coverage (see for_each_pair/for_each_near) can never miss a
    // pair no matter how the two boxes straddle a cell edge.
    void reset(float max_item_diameter);

    void insert(ecs::entity entity, AABB const& box);

    // Invokes callback(entity_a, entity_b) exactly once for every pair of
    // inserted items in the same or an adjacent cell — a safe superset of
    // actual overlaps.
    template <typename Callback>
    void for_each_pair(Callback&& callback) const;

    // Invokes callback(entity) for every inserted item whose home cell
    // could plausibly reach into `box` (same or neighboring cell, with a
    // one-cell margin) — a safe superset.
    template <typename Callback>
    void for_each_near(AABB const& box, Callback&& callback) const;

private:
    struct CellKey {
        std::int32_t x;
        std::int32_t y;
        bool operator==(CellKey const& other) const { return x == other.x && y == other.y; }
    };
    struct CellKeyHash {
        std::size_t operator()(CellKey const& key) const {
            // Standard 2D spatial hash constants (Teschner et al.) — cheap,
            // decent distribution for grid coordinates.
            return (static_cast<std::size_t>(static_cast<std::uint32_t>(key.x)) * 73856093u)
                 ^ (static_cast<std::size_t>(static_cast<std::uint32_t>(key.y)) * 19349663u);
        }
    };

    CellKey cell_of(glm::vec2 const& point) const;

    float _cell_size = 32.0f;
    std::unordered_map<CellKey, std::vector<ecs::entity>, CellKeyHash> _cells;
};

}

#include "templates/SpatialGrid.tpp"
