#pragma once
#include "../Quadtree.hpp"

template <typename Callback>
void physics::Quadtree::collect_pairs(int node_index, std::vector<ecs::entity> &ancestors, Callback &&callback) const
{
    Node const &node = _nodes[node_index];

    for (std::size_t i = 0; i < node.items.size(); ++i)
        for (std::size_t j = i + 1; j < node.items.size(); ++j)
            callback(node.items[i].first, node.items[j].first);

    for (auto const& item : node.items)
        for (ecs::entity ancestor : ancestors)
            callback(ancestor, item.first);

    if (node.is_leaf())
        return;

    std::size_t const before = ancestors.size();
    for (auto const& item : node.items)
        ancestors.push_back(item.first);
    for (int child : node.children)
        collect_pairs(child, ancestors, callback);
    // Not resize(): ecs::entity has no default constructor, and
    // vector::resize() needs one even when only shrinking.
    ancestors.erase(ancestors.begin() + static_cast<std::ptrdiff_t>(before), ancestors.end());
}

template <typename Callback>
void physics::Quadtree::for_each_pair(Callback &&callback) const
{
    if (_nodes.empty())
        return;
    std::vector<ecs::entity> ancestors;
    collect_pairs(0, ancestors, std::forward<Callback>(callback));
}
