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

    Vec3 get_position() const;
    Vec3 get_scale() const;
    Vec3 get_rotation() const;
    Quat get_rotation_quat() const;
};

}
