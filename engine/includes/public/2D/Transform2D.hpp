#pragma once

#include <raylib.h>

#include "SpaceComponent.hpp"

class Transform2D : public SpaceComponent
{
public:
    Transform2D();
    virtual ~Transform2D() = default;

    Vector2 get_local_position() const;
    void set_local_position(const Vector2& position);

    float get_local_rotation() const;
    void set_local_rotation(float rotation);

    Vector2 get_local_scale() const;
    void set_local_scale(const Vector2& scale);

    Vector2 get_world_position() const;
    float get_world_rotation() const;
    Vector2 get_world_scale() const;

private:
    Vector2 localPosition;
    float localRotation;
    Vector2 localScale;
};
