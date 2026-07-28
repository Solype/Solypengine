#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include "Transform.hpp"
#include "ecs/Entity.hpp"

namespace ecs {

struct GlobalTransform {
    std::optional<ecs::entity> _parent;
    Mat4 matrix;
};

}
