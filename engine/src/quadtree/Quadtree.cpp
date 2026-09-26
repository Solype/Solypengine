#include "quadtree/Quadtree.hpp"

namespace {
// kMaxDepth was 6, which caps how fine a region can ever get subdivided
// regardless of how dense it is — a real bottleneck once enough entities
// converge into a tight cluster (this engine's enemies actively chase the
// player, so this isn't a rare case): once a cluster's entities can't be
// split any further, they all land in the same node and collect_pairs
// tests every pair inside it, O(k^2) in that node's item count. Profiled
// live at ~500 entities: 6 produced 24,000-47,000 candidate pairs and
// 42-82ms/frame just for pair testing. 12 lets a dense cluster keep
// subdividing down to the entities' own physical size instead of
// plateauing well above it.
constexpr int kMaxDepth = 12;
constexpr std::size_t kMaxItemsBeforeSplit = 8;
}

bool physics::AABB::contains(AABB const& other) const
{
    return other.min.x >= min.x && other.max.x <= max.x
        && other.min.y >= min.y && other.max.y <= max.y;
}

int physics::Quadtree::allocate_node(AABB const& bounds)
{
    int index;
    if (_active_node_count < static_cast<int>(_nodes.size())) {
        // Reuse a slot left over from a previous, similarly-shaped frame
        // — its `items` vector keeps whatever capacity it grew to last
        // time instead of being freed and regrown from scratch.
        index = _active_node_count;
        _nodes[index].items.clear();
        _nodes[index].children = { -1, -1, -1, -1 };
    } else {
        index = static_cast<int>(_nodes.size());
        _nodes.push_back(Node{});
    }
    _nodes[index].bounds = bounds;
    ++_active_node_count;
    return index;
}

void physics::Quadtree::reset(AABB const& bounds)
{
    _active_node_count = 0;
    allocate_node(bounds); // always lands at index 0: the root
}

void physics::Quadtree::subdivide(int node_index)
{
    AABB const bounds = _nodes[node_index].bounds; // copy: allocate_node() below may reallocate _nodes

    // Split at the centroid of the items that triggered this subdivision,
    // not the node's own geometric midpoint. Tiling `bounds` into 4
    // disjoint quadrants (what insert()'s "fits entirely in one child"
    // check and collect_pairs's sibling-independence both rely on) holds
    // for ANY split point strictly inside `bounds`, not just its midpoint
    // — so this doesn't touch either of those invariants.
    //
    // A fixed midpoint split is fine for data spread roughly evenly
    // across the node, but this engine's enemies actively converge on the
    // player, and a tight swarm sitting off-center (as it usually is) can
    // straddle the same geometric midpoint at several levels in a row —
    // never fitting into a single child, piling up at each of those
    // parent nodes instead of actually separating. Splitting where the
    // items actually are helps, but don't expect miracles from it alone:
    // profiled live, combined with raising kMaxDepth (see above), this
    // brought candidate pairs down from ~55-70/entity to ~30-40/entity at
    // 250-550 entities — a real, worthwhile reduction, not the order-of-
    // magnitude a first back-of-envelope guess suggested. The remaining
    // ratio is because a converging swarm this dense still needs a broad
    // phase with a genuinely different strategy (e.g. a uniform grid
    // sized to entity size, independent of how far a stray bullet has
    // flown) to do much better; this is the incremental, low-risk half of
    // that fix, not the full one.
    glm::vec2 split = (bounds.min + bounds.max) * 0.5f;
    if (!_nodes[node_index].items.empty()) {
        glm::vec2 sum{0.0f, 0.0f};
        for (auto const& item : _nodes[node_index].items)
            sum += (item.second.min + item.second.max) * 0.5f;
        split = sum / static_cast<float>(_nodes[node_index].items.size());

        // Keep it strictly inside the node (10% margin) so no child ever
        // ends up zero-width — e.g. every item exactly on one edge.
        glm::vec2 const margin = (bounds.max - bounds.min) * 0.1f;
        split = glm::clamp(split, bounds.min + margin, bounds.max - margin);
    }

    int const c0 = allocate_node(AABB{ bounds.min, split });
    int const c1 = allocate_node(AABB{ { split.x, bounds.min.y }, { bounds.max.x, split.y } });
    int const c2 = allocate_node(AABB{ { bounds.min.x, split.y }, { split.x, bounds.max.y } });
    int const c3 = allocate_node(AABB{ split, bounds.max });

    _nodes[node_index].children = { c0, c1, c2, c3 };
}

void physics::Quadtree::insert(ecs::entity entity, AABB const& box)
{
    insert(0, entity, box, 0);
}

// Never holds a Node& across a call that might grow `_nodes` (subdivide()
// or a recursive insert() that itself subdivides) — vector growth
// reallocates and invalidates every existing reference into it, so every
// access below re-indexes `_nodes[...]` fresh instead of caching one.
void physics::Quadtree::insert(int node_index, ecs::entity entity, AABB const& box, int depth)
{
    if (!_nodes[node_index].is_leaf()) {
        std::array<int, 4> const children = _nodes[node_index].children;
        for (int child : children) {
            if (_nodes[child].bounds.contains(box)) {
                insert(child, entity, box, depth + 1);
                return;
            }
        }
        // Straddles the split: stays at this node instead of being
        // pushed into a child it doesn't fully fit in.
        _nodes[node_index].items.emplace_back(entity, box);
        return;
    }

    if (depth >= kMaxDepth || _nodes[node_index].items.size() < kMaxItemsBeforeSplit) {
        _nodes[node_index].items.emplace_back(entity, box);
        return;
    }

    subdivide(node_index);

    std::vector<std::pair<ecs::entity, AABB>> existing = std::move(_nodes[node_index].items);
    _nodes[node_index].items.clear();

    std::vector<std::pair<ecs::entity, AABB>> stays_here;
    for (auto const& item : existing) {
        std::array<int, 4> const children = _nodes[node_index].children;
        bool placed = false;
        for (int child : children) {
            if (_nodes[child].bounds.contains(item.second)) {
                insert(child, item.first, item.second, depth + 1);
                placed = true;
                break;
            }
        }
        if (!placed)
            stays_here.push_back(item);
    }
    _nodes[node_index].items = std::move(stays_here);

    insert(node_index, entity, box, depth); // now a non-leaf, takes the branch above
}
