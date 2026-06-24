#pragma once

#include <raylib.h>

#include "SpaceComponent.hpp"

class Transform2D : public SpaceComponent
{
public:
    Transform2D();
    virtual ~Transform2D() = default;

    virtual void tick(float deltaTime) override;


    Vector2 get_local_position() const;
    void set_local_position(const Vector2& position);

    float get_local_rotation() const;
    void set_local_rotation(float rotation);

    Vector2 get_local_scale() const;
    void set_local_scale(const Vector2& scale);

    Vector2 get_world_position() const;
    float get_world_rotation() const;
    Vector2 get_world_scale() const;


protected:
    Matrix build_local_matrix() const override;

private:

    Vector2 localPosition{0.0f, 0.0f};
    float localRotation = 0.0f;
    Vector2 localScale{1.0f, 1.0f};
};
