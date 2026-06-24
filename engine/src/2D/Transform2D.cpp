#include "public/2D/Transform2D.hpp"
#include "public/utils/VectorUtils.hpp"
#include <raymath.h>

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

float Transform2D::get_local_rotation() const
{
    return localRotation;
}
Vector2 Transform2D::get_local_scale() const
{
    return localScale;
}


void Transform2D::set_local_position(const Vector2& position)
{
    if (Vector2Equals(localPosition, position))
        return;

    localPosition = position;
    mark_dirty();
}

void Transform2D::set_local_rotation(float rotation)
{
    if (FloatEquals(localRotation, rotation))
        return;

    localRotation = rotation;
    mark_dirty();
}

void Transform2D::set_local_scale(const Vector2& scale)
{
    if (Vector2Equals(localScale, scale))
        return;

    localScale = scale;
    mark_dirty();
}


Vector2 Transform2D::get_world_position() const
{
    Vector3 p = Vector3Transform(
        {0.0f, 0.0f, 0.0f},
        get_world_matrix()
    );
    return { p.x, p.y };
}

float Transform2D::get_world_rotation() const
{
    Matrix world = get_world_matrix();

    return atan2f( world.m1, world.m0 ) * RAD2DEG;
}

Vector2 Transform2D::get_world_scale() const
{
    Matrix world = get_world_matrix();

    return {
        sqrtf(
            world.m0 * world.m0 +
            world.m1 * world.m1
        ),
        sqrtf(
            world.m4 * world.m4 +
            world.m5 * world.m5
        )
    };
}

Matrix Transform2D::build_local_matrix() const
{
    Matrix scale = MatrixScale(localScale.x, localScale.y, 1.0f);
    Matrix rotation = MatrixRotateZ(localRotation * DEG2RAD);
    Matrix translation = MatrixTranslate(localPosition.x, localPosition.y, 0.0f);

    return MatrixMultiply(MatrixMultiply(scale, rotation), translation);
}

// Transform2D.cpp

#include <raylib.h>
#include <string>

void Transform2D::tick(float delta)
{
    Vector2 worldPos = get_world_position();

    DrawText(
        TextFormat(
            "(%.1f, %.1f)",
            worldPos.x,
            worldPos.y
        ),
        static_cast<int>(worldPos.x),
        static_cast<int>(worldPos.y),
        16,
        RED
    );
}

