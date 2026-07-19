#include "public/EngineTransform.hpp"

#include <algorithm>
#include <cmath>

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

Matrix EngineTransform::build_local_matrix() const
{
    Matrix scale = MatrixScale(
        localScale.x,
        localScale.y,
        localScale.z);

    Matrix rotation = QuaternionToMatrix(localRotation);

    Matrix translation = MatrixTranslate(
        localPosition.x,
        localPosition.y,
        localPosition.z);

    return MatrixMultiply(
        MatrixMultiply(scale, rotation),
        translation);
}

Matrix EngineTransform::get_local_matrix() const
{
    if (localDirty)
    {
        localMatrix = build_local_matrix();
        localDirty = false;
    }

    return localMatrix;
}

Matrix EngineTransform::get_world_matrix() const
{
    if (!worldDirty)
        return worldMatrix;

    Matrix local = get_local_matrix();

    if (parent)
    {
        worldMatrix = MatrixMultiply(
            local,
            parent->get_world_matrix());
    }
    else
    {
        worldMatrix = local;
    }

    worldDirty = false;

    return worldMatrix;
}

Vector3 EngineTransform::get_local_position() const
{
    return localPosition;
}

void EngineTransform::set_local_position(const Vector3& position)
{
    if (Vector3Equals(localPosition, position))
        return;

    localPosition = position;
    mark_dirty();
}

Quaternion EngineTransform::get_local_rotation() const
{
    return localRotation;
}

void EngineTransform::set_local_rotation(const Quaternion& rotation)
{
    if (QuaternionEquals(localRotation, rotation))
        return;

    localRotation = rotation;
    mark_dirty();
}

Vector3 EngineTransform::get_local_scale() const
{
    return localScale;
}

void EngineTransform::set_local_scale(const Vector3& scale)
{
    if (Vector3Equals(localScale, scale))
        return;

    localScale = scale;
    mark_dirty();
}

Vector3 EngineTransform::get_world_position() const
{
    return Vector3Transform(
        {0.0f, 0.0f, 0.0f},
        get_world_matrix());
}

Quaternion EngineTransform::get_world_rotation() const
{
    return QuaternionFromMatrix(get_world_matrix());
}

Vector3 EngineTransform::get_world_scale() const
{
    Matrix world = get_world_matrix();

    return {
        sqrtf(world.m0 * world.m0 + world.m1 * world.m1 + world.m2 * world.m2),
        sqrtf(world.m4 * world.m4 + world.m5 * world.m5 + world.m6 * world.m6),
        sqrtf(world.m8 * world.m8 + world.m9 * world.m9 + world.m10 * world.m10)
    };
}
