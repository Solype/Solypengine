#pragma once
#include "../SpatialGrid.hpp"
#include <array>
#include <utility>

template <typename Callback>
void physics::SpatialGrid::for_each_pair(Callback &&callback) const
{
    // Exactly 4 of the 8 neighbor directions — enumerating every OCCUPIED
    // cell and pairing it against itself plus these 4 "forward" neighbors
    // covers every adjacent occupied pair exactly once: for any two
    // adjacent cells, whichever one is "behind" the other in this offset
    // set reaches the other when it's its turn to be the current cell, so
    // nothing needs the other 4 (their mirror image) too.
    static constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> kForwardNeighbors{{
        {1, 0}, {0, 1}, {1, 1}, {1, -1}
    }};

    for (auto const& [key, items] : _cells) {
        for (std::size_t i = 0; i < items.size(); ++i)
            for (std::size_t j = i + 1; j < items.size(); ++j)
                callback(items[i], items[j]);

        for (auto const& [dx, dy] : kForwardNeighbors) {
            auto const it = _cells.find(CellKey{ key.x + dx, key.y + dy });
            if (it == _cells.end())
                continue;
            for (ecs::entity a : items)
                for (ecs::entity b : it->second)
                    callback(a, b);
        }
    }
}

template <typename Callback>
void physics::SpatialGrid::for_each_near(AABB const &box, Callback &&callback) const
{
    // One cell of margin on each side: an item whose own box reaches into
    // `box` might have its home cell (picked by its center — see insert())
    // just outside `box`'s own cell range.
    glm::vec2 const margin{ _cell_size, _cell_size };
    CellKey const min_key = cell_of(box.min - margin);
    CellKey const max_key = cell_of(box.max + margin);

    for (std::int32_t x = min_key.x; x <= max_key.x; ++x) {
        for (std::int32_t y = min_key.y; y <= max_key.y; ++y) {
            auto const it = _cells.find(CellKey{ x, y });
            if (it == _cells.end())
                continue;
            for (ecs::entity entity : it->second)
                callback(entity);
        }
    }
}
