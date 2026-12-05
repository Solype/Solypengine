#include "physics/AABB.hpp"

bool physics::AABB::contains(AABB const& other) const
{
    return other.min.x >= min.x && other.max.x <= max.x
        && other.min.y >= min.y && other.max.y <= max.y;
}

bool physics::AABB::overlaps(AABB const& other) const
{
    return min.x <= other.max.x && max.x >= other.min.x
        && min.y <= other.max.y && max.y >= other.min.y;
}
