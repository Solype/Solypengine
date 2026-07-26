#pragma once

#include "RenderId.hpp"
#include "Color.hpp"

namespace components3d {

struct MeshRenderer {
    renderer::AssetId mesh;
    renderer::AssetId material;
    renderer::ObjectRenderId renderHandle;
    Color tint = Color::White;
    bool castShadows = true;
};

struct Light {
    enum class Type { Point, Directional, Spot };

    Type type = Type::Point;
    Color color = Color::White;
    float intensity = 1.f;
    float range = 10.f;
    float innerConeAngle = 0.f;
    float outerConeAngle = 0.785f;
    renderer::ObjectRenderId renderHandle;
};

struct Camera {
    float fov = 60.f;
    float nearPlane = 0.1f;
    float farPlane = 1000.f;
    bool isActive = true;
};

}
