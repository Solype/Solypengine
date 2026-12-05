#include "spatialgrid/SpatialGrid.hpp"
#include <algorithm>
#include <cmath>

void physics::SpatialGrid::reset(float max_item_diameter)
{
    // Fully cleared, not just each bucket's contents: unlike a hierarchy's
    // bounded node count (capped by entity count), the set of DISTINCT
    // cell coordinates ever touched grows with how far entities wander
    // over the whole session, not with how many exist right now — keeping
    // stale entries around would leak memory and make every future
    // for_each_pair/for_each_near walk cells nothing lives in anymore.
    _cells.clear();

    _cell_size = std::max(max_item_diameter * 1.5f, 8.0f);
}

void physics::SpatialGrid::insert(ecs::entity entity, AABB const& box)
{
    glm::vec2 const center = (box.min + box.max) * 0.5f;
    _cells[cell_of(center)].push_back(entity);
}

physics::SpatialGrid::CellKey physics::SpatialGrid::cell_of(glm::vec2 const& point) const
{
    return {
        static_cast<std::int32_t>(std::floor(point.x / _cell_size)),
        static_cast<std::int32_t>(std::floor(point.y / _cell_size)),
    };
}
