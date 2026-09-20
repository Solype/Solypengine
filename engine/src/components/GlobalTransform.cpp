
#include "components/GlobalTransform.hpp"
#include "glm/gtc/quaternion.hpp"
#include "glm/trigonometric.hpp"

Vec3 ecs::GlobalTransform::get_position() const
{
    return {
        this->matrix[3][0],
        this->matrix[3][1],
        this->matrix[3][2]
    };
}

Vec3 ecs::GlobalTransform::get_scale() const
{
    return {
        glm::length(Vec3(this->matrix[0])),
        glm::length(Vec3(this->matrix[1])),
        glm::length(Vec3(this->matrix[2]))
    };
}

Quat ecs::GlobalTransform::get_rotation_quat() const
{
    Vec3 scale = this->get_scale();

    glm::mat3 rot;
    rot[0] = glm::vec3(this->matrix[0]) / scale.x;
    rot[1] = glm::vec3(this->matrix[1]) / scale.y;
    rot[2] = glm::vec3(this->matrix[2]) / scale.z;

    return glm::quat_cast(rot);
}

Vec3 ecs::GlobalTransform::get_rotation() const
{
    return glm::degrees(glm::eulerAngles(this->get_rotation_quat()));
}
