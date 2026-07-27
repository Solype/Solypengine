#include "public/utils/GlobalTransform.hpp"
#include "public/utils/Transform.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>

Vec3 GlobalTransform::get_global_position() const
{
    return Vec3(_worldMatrix[3]);
}

glm::quat GlobalTransform::get_global_rotation() const
{
    Vec3 col0 = glm::normalize(Vec3(_worldMatrix[0]));
    Vec3 col1 = glm::normalize(Vec3(_worldMatrix[1]));
    Vec3 col2 = glm::normalize(Vec3(_worldMatrix[2]));

    return glm::quat_cast(glm::mat3(col0, col1, col2));
}

const Mat4& GlobalTransform::get_global_matrix(void) const
{
    return _worldMatrix;
}

void GlobalTransform::set_computed_world_matrix(const Mat4& worldMatrix)
{
    _worldMatrix = worldMatrix;
}


Vec3 GlobalTransform::get_global_scale() const
{
    return Vec3(
        glm::length(Vec3(_worldMatrix[0])),
        glm::length(Vec3(_worldMatrix[1])),
        glm::length(Vec3(_worldMatrix[2]))
    );
}

void GlobalTransform::set_global_transform(const Vec3& position, const glm::quat& rotation, const Vec3& scale, const glm::mat4* parentWorldMatrix)
{
    if (!parentWorldMatrix)
    {
        _local.set_local_position(position);
        _local.set_local_rotation(rotation);
        _local.set_local_scale(scale);
        return;
    }

    // world = parent * local  =>  local = inverse(parent) * world
    glm::mat4 desiredWorld = glm::translate(glm::mat4(1.0f), position)
                           * glm::mat4_cast(rotation)
                           * glm::scale(glm::mat4(1.0f), scale);

    glm::mat4 parentInverse = glm::inverse(*parentWorldMatrix);
    glm::mat4 newLocal = parentInverse * desiredWorld;

    decompose_and_set_local(newLocal);
}

void GlobalTransform::set_global_position(const Vec3& position, const glm::mat4* parentWorldMatrix)
{
    set_global_transform(position, get_global_rotation(), get_global_scale(), parentWorldMatrix);
}

void GlobalTransform::decompose_and_set_local(const glm::mat4& m)
{
    Vec3 position = Vec3(m[3]);

    Vec3 col0 = Vec3(m[0]);
    Vec3 col1 = Vec3(m[1]);
    Vec3 col2 = Vec3(m[2]);

    Vec3 scale(glm::length(col0), glm::length(col1), glm::length(col2));

    glm::mat3 rotationMatrix(col0 / scale.x, col1 / scale.y, col2 / scale.z);
    glm::quat rotation = glm::quat_cast(rotationMatrix);

    _local.set_local_position(position);
    _local.set_local_rotation(rotation);
    _local.set_local_scale(scale);
}
