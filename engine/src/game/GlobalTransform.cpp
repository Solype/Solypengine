#include "public/utils/GlobalTransform.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>

glm::vec3 GlobalTransform::get_global_position() const
{
    return glm::vec3(_worldMatrix[3]);
}

glm::quat GlobalTransform::get_global_rotation() const
{
    glm::vec3 col0 = glm::normalize(glm::vec3(_worldMatrix[0]));
    glm::vec3 col1 = glm::normalize(glm::vec3(_worldMatrix[1]));
    glm::vec3 col2 = glm::normalize(glm::vec3(_worldMatrix[2]));

    return glm::quat_cast(glm::mat3(col0, col1, col2));
}

glm::vec3 GlobalTransform::get_global_scale() const
{
    return glm::vec3(
        glm::length(glm::vec3(_worldMatrix[0])),
        glm::length(glm::vec3(_worldMatrix[1])),
        glm::length(glm::vec3(_worldMatrix[2]))
    );
}

void GlobalTransform::set_global_transform(const glm::vec3& position,
                                            const glm::quat& rotation,
                                            const glm::vec3& scale,
                                            const glm::mat4* parentWorldMatrix)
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

void GlobalTransform::set_global_position(const glm::vec3& position, const glm::mat4* parentWorldMatrix)
{
    set_global_transform(position, get_global_rotation(), get_global_scale(), parentWorldMatrix);
}

void GlobalTransform::decompose_and_set_local(const glm::mat4& m)
{
    glm::vec3 position = glm::vec3(m[3]);

    glm::vec3 col0 = glm::vec3(m[0]);
    glm::vec3 col1 = glm::vec3(m[1]);
    glm::vec3 col2 = glm::vec3(m[2]);

    glm::vec3 scale(glm::length(col0), glm::length(col1), glm::length(col2));

    glm::mat3 rotationMatrix(col0 / scale.x, col1 / scale.y, col2 / scale.z);
    glm::quat rotation = glm::quat_cast(rotationMatrix);

    _local.set_local_position(position);
    _local.set_local_rotation(rotation);
    _local.set_local_scale(scale);
}
