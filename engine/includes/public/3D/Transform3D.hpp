#pragma once

#include <raylib.h>

#include "SpaceComponent.hpp"

class Transform3D : public SpaceComponent
{
public:
    Transform3D();
    virtual ~Transform3D() = default;

    virtual void tick(float deltaTime) override;


    Vector3 get_local_position() const;
    void set_local_position(const Vector3& position);

    float get_local_rotation() const;
    void set_local_rotation(float rotation);

    Vector3 get_local_scale() const;
    void set_local_scale(const Vector3& scale);

    Vector3 get_world_position() const;
    float get_world_rotation() const;
    Vector3 get_world_scale() const;


protected:
    Matrix build_local_matrix() const override;

private:

    Vector3 localPosition{0.0f, 0.0f};
    float localRotation = 0.0f;
    Vector3 localScale{1.0f, 1.0f};
};
