#pragma once

#include <raylib.h>

#include "SpaceComponent.hpp"

class Transform3D : public SpaceComponent
{
public:
    Vector3 position {0.0f, 0.0f, 0.0f};
    Vector3 rotation {0.0f, 0.0f, 0.0f};
    Vector3 scale {1.0f, 1.0f, 1.0f};
};
