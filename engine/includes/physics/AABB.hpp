#pragma once

#include <glm/glm.hpp>

namespace physics {

struct AABB {
    glm::vec2 min;
    glm::vec2 max;

    bool contains(AABB const& other) const;
    bool overlaps(AABB const& other) const;
};

}
