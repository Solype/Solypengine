
#include "public/EngineTransform.hpp"
#include <algorithm>

EngineTransform* EngineTransform::get_parent() const
{
    return parent;
}

const std::vector<EngineTransform*>& EngineTransform::get_children() const
{
    return children;
}

void EngineTransform::attach_to(EngineTransform* newParent)
{
    detach();

    parent = newParent;

    if (parent)
        parent->children.push_back(this);

    mark_dirty();
}

void EngineTransform::detach()
{
    if (!parent)
        return;

    auto& siblings = parent->children;

    siblings.erase(
        std::remove(siblings.begin(), siblings.end(), this),
        siblings.end());

    parent = nullptr;

    mark_dirty();
}

void EngineTransform::mark_dirty()
{
    localDirty = true;
    worldDirty = true;

    for (auto* child : children)
        child->mark_dirty();
}

glm::mat4 EngineTransform::build_local_matrix() const
{
    // Convention glm (column-vector) : M = T * R * S
    // Un point local est transformé ainsi : world_point = T * R * S * local_point
    glm::mat4 translation = glm::translate(glm::mat4(1.0f), localPosition);
    glm::mat4 rotation = glm::mat4_cast(localRotation);
    glm::mat4 scale = glm::scale(glm::mat4(1.0f), localScale);

    return translation * rotation * scale;
}

glm::mat4 EngineTransform::get_local_matrix() const
{
    if (localDirty)
    {
        localMatrix = build_local_matrix();
        localDirty = false;
    }

    return localMatrix;
}

glm::mat4 EngineTransform::get_world_matrix() const
{
    if (!worldDirty)
        return worldMatrix;

    glm::mat4 local = get_local_matrix();

    if (parent)
    {
        // parent_world appliqué APRES local : world = parent_world * local
        worldMatrix = parent->get_world_matrix() * local;
    }
    else
    {
        worldMatrix = local;
    }

    worldDirty = false;

    return worldMatrix;
}

glm::vec3 EngineTransform::get_local_position() const
{
    return localPosition;
}

void EngineTransform::set_local_position(const glm::vec3& position)
{
    if (localPosition == position)
        return;

    localPosition = position;
    mark_dirty();
}

glm::quat EngineTransform::get_local_rotation() const
{
    return localRotation;
}

void EngineTransform::set_local_rotation(const glm::quat& rotation)
{
    if (localRotation == rotation)
        return;

    localRotation = rotation;
    mark_dirty();
}

glm::vec3 EngineTransform::get_local_scale() const
{
    return localScale;
}

void EngineTransform::set_local_scale(const glm::vec3& scale)
{
    if (localScale == scale)
        return;

    localScale = scale;
    mark_dirty();
}

glm::vec3 EngineTransform::get_world_position() const
{
    glm::mat4 world = get_world_matrix();
    return glm::vec3(world[3]); // colonne de translation
}

glm::quat EngineTransform::get_world_rotation() const
{
    glm::mat4 world = get_world_matrix();

    // Normaliser les axes pour ignorer le scale avant extraction (comme raylib le fait implicitement)
    glm::vec3 col0 = glm::normalize(glm::vec3(world[0]));
    glm::vec3 col1 = glm::normalize(glm::vec3(world[1]));
    glm::vec3 col2 = glm::normalize(glm::vec3(world[2]));

    glm::mat3 rotationOnly(col0, col1, col2);
    return glm::quat_cast(rotationOnly);
}

glm::vec3 EngineTransform::get_world_scale() const
{
    glm::mat4 world = get_world_matrix();

    return glm::vec3(
        glm::length(glm::vec3(world[0])),
        glm::length(glm::vec3(world[1])),
        glm::length(glm::vec3(world[2]))
    );
}
