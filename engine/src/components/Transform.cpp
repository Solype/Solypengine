// Transform.cpp
#include "components/Transform.hpp"
#include <glm/gtc/matrix_transform.hpp>

Mat4 ecs::Transform::get_local_matrix() const
{
    Mat4 translation = glm::translate(Mat4(1.0f), this->_local_position);
    Mat4 rotation = glm::mat4_cast(this->_local_rotation);
    Mat4 scale = glm::scale(glm::mat4(1.0f), this->_local_scale);
    return translation * rotation * scale;
}

Vec3 ecs::Transform::get_local_position() const
{
    return this->_local_position;
}

void ecs::Transform::set_local_position(const Vec3& position)
{
    if (this->_local_position == position) {
        return;
    }
    this->_is_dirty = true;
    this->_local_position = position;
}

void ecs::Transform::teleport(const Vec3& position)
{
    this->_is_dirty = true;
    ++this->_teleports;
    this->_local_position = position;
}

bool ecs::Transform::has_teleported() const
{
    return this->_teleports != this->_teleports_placed;
}

std::uint8_t ecs::Transform::teleports() const
{
    return this->_teleports;
}

void ecs::Transform::set_teleports(std::uint8_t count)
{
    this->_is_dirty = this->_is_dirty || this->_teleports != count;
    this->_teleports = count;
}

Quat ecs::Transform::get_local_rotation() const
{
    return this->_local_rotation;
}

void ecs::Transform::set_local_rotation(const Quat& rotation)
{
    if (this->_local_rotation == rotation) {
        return;
    }
    this->_is_dirty = true;
    this->_local_rotation = rotation;
}


Vec3 ecs::Transform::get_local_scale() const
{
    return this->_local_scale;
}

void ecs::Transform::set_local_scale(const Vec3& scale)
{
    if (this->_local_scale == scale) {
        return;
    }
    this->_is_dirty = true;
    this->_local_scale = scale;
}

void ecs::Transform::mark_dirty()
{
    this->_is_dirty = true;
}

void ecs::Transform::reset_dirty()
{
    this->_is_dirty = false;
    this->_teleports_placed = this->_teleports;
}

bool ecs::Transform::is_dirty() const
{
    return this->_is_dirty;
}

bool ecs::Transform::operator==(const ecs::Transform &other) const
{
    return this->_local_position == other._local_position
        && this->_local_rotation == other._local_rotation
        && this->_local_scale == other._local_scale;
}
