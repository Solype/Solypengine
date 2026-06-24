#include "public/2D/Transform2D.hpp"

Transform2D::Transform2D()
    : localPosition{0.0f, 0.0f},
      localRotation(0.0f),
      localScale{1.0f, 1.0f}
{
}

Vector2 Transform2D::get_local_position() const
{
    return localPosition;
}

void Transform2D::set_local_position(const Vector2& newlocal_Position)
{
    localPosition = newlocal_Position;
}

float Transform2D::get_local_rotation() const
{
    return localRotation;
}

void Transform2D::set_local_rotation(float newlocal_Rotation)
{
    localRotation = newlocal_Rotation;
}

Vector2 Transform2D::get_local_scale() const
{
    return localScale;
}

void Transform2D::set_local_scale(const Vector2& newScale)
{
    localScale = newScale;
}

Vector2 Transform2D::get_world_position() const
{
    auto parent =
        dynamic_cast<Transform2D*>(get_parent());

    if (!parent)
    {
        return localPosition;
    }

    Vector2 parentWorld =
        parent->get_world_position();

    return {
        parentWorld.x + localPosition.x,
        parentWorld.y + localPosition.y
    };
}

float Transform2D::get_world_rotation() const
{
    auto parent =
        dynamic_cast<Transform2D*>(get_parent());

    if (!parent)
    {
        return localRotation;
    }

    return parent->get_world_rotation()
         + localRotation;
}

Vector2 Transform2D::get_world_scale() const
{
    auto parent =
        dynamic_cast<Transform2D*>(get_parent());

    if (!parent)
    {
        return localScale;
    }

    Vector2 parentScale =
        parent->get_world_scale();

    return {
        parentScale.x * localScale.x,
        parentScale.y * localScale.y
    };
}
