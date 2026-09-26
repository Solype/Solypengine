#pragma once

#include "RenderId.hpp"
#include "Color.hpp"
#include <glm/glm.hpp>

namespace components3d {

// Mesh/material-asset-backed rendering — not wired into any render
// system yet (no mesh-loading asset pipeline exists), kept as scaffolding
// for when one does. Not registered by Core::register_native_components
// on purpose: an unregistered component can still be defined here, it
// just can't be emplaced on an entity yet.
struct MeshRenderer {
    renderer::AssetId mesh;
    renderer::AssetId material;
    renderer::ObjectRenderId renderHandle;
    renderer::Color tint = renderer::Color::White;
    bool castShadows = true;
};

struct Light {
    enum class Type { Point, Directional, Spot };

    Type type = Type::Point;
    renderer::Color color = renderer::Color::White;
    float intensity = 1.f;
    float range = 10.f;
    float innerConeAngle = 0.f;
    float outerConeAngle = 0.785f;
    renderer::ObjectRenderId renderHandle;
};

// A box, centered on the entity's own GlobalTransform position like every
// other 3d component. RaylibRenderSystem positions it resting on the
// render-space ground plane (half its own height below the position,
// half above) rather than reading a height from gameplay data — see that
// system's own comment on the gameplay-to-render mapping. Rotation is not
// applied to the drawn box (raylib's plain DrawCube doesn't take one) —
// a deliberate scope cut, not an oversight.
struct Cuboid {
    glm::vec3 size{1.0f, 1.0f, 1.0f};
    renderer::Color color = renderer::Color::White;
};

// A sphere, same ground-resting convention as Cuboid (its own radius
// above the ground plane).
struct Sphere3D {
    float radius = 0.5f;
    renderer::Color color = renderer::Color::White;
};

// A perspective camera, positioned as a fixed chase-cam offset from this
// entity's own GlobalTransform position (typically driven by something
// like a camera-follow system) — `height` above the render-space ground
// plane, `back_distance` behind it along render-space Z, always looking
// straight down at its own ground-plane spot from there. Same "position
// is everything, no separate target/offset component" convention
// components2d::Camera2D already uses. Only one Camera should be `active`
// at a time; RaylibRenderSystem uses the first active one it finds and
// falls back to the 2d pass (Camera2D, or plain screen space) if none is
// active.
struct Camera {
    float fov = 60.0f;
    float near_plane = 0.1f;
    float far_plane = 1000.0f;
    float height = 140.0f;
    float back_distance = 160.0f;
    bool active = true;
};

}
