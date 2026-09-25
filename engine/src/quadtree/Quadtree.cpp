#include "quadtree/Quadtree.hpp"

namespace {
constexpr int kMaxDepth = 6;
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
    glm::vec2 const mid = (bounds.min + bounds.max) * 0.5f;

    int const c0 = allocate_node(AABB{ bounds.min, mid });
    int const c1 = allocate_node(AABB{ { mid.x, bounds.min.y }, { bounds.max.x, mid.y } });
    int const c2 = allocate_node(AABB{ { bounds.min.x, mid.y }, { mid.x, bounds.max.y } });
    int const c3 = allocate_node(AABB{ mid, bounds.max });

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
