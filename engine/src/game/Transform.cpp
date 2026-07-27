// Transform.cpp
#include "public/utils/Transform.hpp"
#include <glm/gtc/matrix_transform.hpp>

Mat4 Transform::get_local_matrix() const
{
    Mat4 translation = glm::translate(Mat4(1.0f), localPosition);
    Mat4 rotation = glm::mat4_cast(localRotation);
    Mat4 scale = glm::scale(glm::mat4(1.0f), localScale);
    return translation * rotation * scale;
}

Vec3 Transform::get_local_position() const
{
    return localPosition;
}

void Transform::set_local_position(const Vec3& position)
{
    localPosition = position;
}

Quat Transform::get_local_rotation() const
{
    return localRotation;
}

void Transform::set_local_rotation(const Quat& rotation)
{
    localRotation = rotation;
}


Vec3 Transform::get_local_scale() const
{
    return localScale;
}

void Transform::set_local_scale(const Vec3& scale)
{
    localScale = scale;
}

bool Transform::operator==(const Transform &other) const
{
    return this->localPosition == other.localPosition && this->localRotation == other.localRotation && this->localScale == other.localScale;
}
