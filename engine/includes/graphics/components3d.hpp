#pragma once

#include "RenderId.hpp"
#include "Color.hpp"
#include <glm/glm.hpp>

namespace components3d {

// Draws a model loaded from an assets::ModelAsset (register it on the
// AssetStore, put the returned id here), static or skinned — add a
// SkeletalAnimation next to it to play one of the file's animations.
//
// Placement follows the other 3d components: the model's origin sits at
// the entity's ground position and altitude (Transform z), yawed by its
// gameplay-plane rotation. The model is expected Y-up (glTF convention);
// the entity's forward (gameplay -local Y, see e.g. bullethell's
// PlayerControlSystem) comes out as model-space -Z.
//
// offset/rotation/scale are an import fix-up applied in model space
// before the entity's own transform — for assets authored at another
// scale, facing another way, or with their origin off-center. glTF
// characters usually face +Z, so they want rotation = {0, 180, 0} to
// face the entity's forward.
struct MeshRenderer {
    renderer::AssetId model{0};
    renderer::Color tint = renderer::Color::White;
    glm::vec3 offset{0.0f, 0.0f, 0.0f};
    glm::vec3 rotation{0.0f, 0.0f, 0.0f}; // degrees, applied X then Y then Z
    float scale = 1.0f;
};

// Plays animation `clip` (index into the model file's animations) of the
// entity's MeshRenderer. SkeletalAnimationSystem advances `time` by
// dt * speed while `playing`; the renderer turns it into a frame, looping
// or holding the last frame depending on `looping`. Switching clips is up
// to the game — reset `time` to 0 when doing so to start from the top.
struct SkeletalAnimation {
    int clip = 0;
    float time = 0.0f;
    float speed = 1.0f;
    bool looping = true;
    bool playing = true;
};

// Not wired into the renderer yet (everything is unlit) — kept as the
// shape a light component will take. Not registered.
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

// A box, placed from the entity's own GlobalTransform like every other 3d
// component: its bottom face sits at the entity's altitude (Transform z,
// 0 = resting on the ground — see RaylibRenderSystem's gameplay-to-render
// mapping), and it's yawed by the entity's rotation in the gameplay
// plane. `size` is (width, height, depth) in render axes: x and z lie on
// the ground plane, y is height.
struct Cuboid {
    glm::vec3 size{1.0f, 1.0f, 1.0f};
    renderer::Color color = renderer::Color::White;
};

// A sphere, same altitude convention as Cuboid (its lowest point at the
// entity's altitude).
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
