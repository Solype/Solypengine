#pragma once

#include "components/GlobalTransform.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/components3d.hpp"
#include <glm/glm.hpp>
#include <cmath>
#include <optional>

namespace renderer {

// The rectangle a components3d::Billboard covers in the world, as seen by
// `view` (its Facing turns it toward the camera): render space (see
// swap_yz), its top-left corner and the edges from there to the top-right
// and bottom-left corners. Both renderers draw it from this, and
// pick_billboard below hits it.
struct Panel {
    glm::vec3 top_left{ 0.0f };
    glm::vec3 across{ 1.0f, 0.0f, 0.0f };
    glm::vec3 down{ 0.0f, -1.0f, 0.0f };
};

// A Billboard's or Text3D's (right, up) directions, render space, unit
// length, for its facing.
inline void facing_basis(components3d::Facing facing, ecs::GlobalTransform const& global, glm::vec3 position,
    CameraView const& view, glm::vec3& right, glm::vec3& up)
{
    switch (facing) {
        case components3d::Facing::Camera:
            right = view.right;
            up = view.up;
            return;
        case components3d::Facing::Upright: {
            up = { 0.0f, 1.0f, 0.0f };
            glm::vec3 to_camera = view.eye - position;
            to_camera.y = 0.0f;
            if (glm::length(to_camera) < 1e-4f)
                to_camera = { -view.forward.x, 0.0f, -view.forward.z };
            right = glm::normalize(glm::cross(up, glm::normalize(to_camera)));
            return;
        }
        case components3d::Facing::Fixed:
            // The entity's own local Z (up), and -X: seen from the front
            // (looking along +local Y, toward the entity's back), local X
            // points left, the gameplay-to-render swap flipping
            // handedness — just as +X is on the right of someone facing
            // -Y.
            right = -glm::normalize(swap_yz(glm::vec3(global.matrix[0])));
            up = glm::normalize(swap_yz(glm::vec3(global.matrix[2])));
            return;
    }
}

inline Panel billboard_panel(components3d::Billboard const& billboard, ecs::GlobalTransform const& global,
    CameraView const& view)
{
    glm::vec3 const position = swap_yz(global.get_position() + billboard.offset);
    glm::vec3 right;
    glm::vec3 up;
    facing_basis(billboard.facing, global, position, view, right, up);
    Vec3 const scale = global.get_scale();
    float const width = billboard.size.x * scale.x;
    float const height = billboard.size.y * scale.z;
    Panel panel;
    panel.top_left = position - right * (billboard.pivot.x * width) + up * (billboard.pivot.y * height);
    panel.across = right * width;
    panel.down = -up * height;
    return panel;
}

// Where a ray meets a panel.
struct PanelHit {
    // Along the ray, from its origin (world units with a unit direction).
    float distance = 0.0f;
    // On the panel, in texture coordinates: (0, 0) top-left, (1, 1)
    // bottom-right. Times a render target's size, it's the canvas pixel
    // (components2d::CanvasTarget) under the ray.
    glm::vec2 uv{ 0.0f };
};

// The ray from `origin` along `direction` (gameplay space) against
// `panel`, from either side. Nothing if it misses or the panel is behind.
inline std::optional<PanelHit> raycast_panel(Panel const& panel, glm::vec3 origin, glm::vec3 direction)
{
    glm::vec3 const o = swap_yz(origin);
    glm::vec3 const d = swap_yz(direction);
    glm::vec3 const normal = glm::cross(panel.across, panel.down);
    float const facing = glm::dot(d, normal);
    if (std::abs(facing) < 1e-9f)
        return std::nullopt;
    float const distance = glm::dot(panel.top_left - o, normal) / facing;
    if (distance <= 0.0f)
        return std::nullopt;
    glm::vec3 const local = o + d * distance - panel.top_left;
    glm::vec2 const uv{ glm::dot(local, panel.across) / glm::dot(panel.across, panel.across),
                        glm::dot(local, panel.down) / glm::dot(panel.down, panel.down) };
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
        return std::nullopt;
    return PanelHit{ distance, uv };
}

// What's under screen pixel `screen_point` (the mouse, say) of the
// billboard: for an interactive in-world screen, a menu drawn into a
// render target and shown on a Billboard. `view` is the screen's (the
// CameraView resource). This one sees through walls: see the overload
// below for what is in front of the billboard.
inline std::optional<PanelHit> pick_billboard(CameraView const& view, glm::vec2 screen_point,
    components3d::Billboard const& billboard, ecs::GlobalTransform const& global)
{
    if (!view.active)
        return std::nullopt;
    return raycast_panel(billboard_panel(billboard, global, view), view.eye_position(),
        view.screen_to_direction(screen_point));
}

// The same, unless something solid stands between the eye and the
// billboard: `occluders` is the SceneOccluders resource, `ignore` entities
// it skips (the billboard's own stand, say, when the panel sits inside
// it).
inline std::optional<PanelHit> pick_billboard(CameraView const& view, glm::vec2 screen_point,
    components3d::Billboard const& billboard, ecs::GlobalTransform const& global,
    SceneOccluders const& occluders, std::initializer_list<std::size_t> ignore = {})
{
    std::optional<PanelHit> const hit = pick_billboard(view, screen_point, billboard, global);
    if (!hit)
        return std::nullopt;
    // A little short of the panel: what it is mounted on doesn't count.
    constexpr float kSlack = 0.25f;
    if (occluders.raycast(view.eye_position(), view.screen_to_direction(screen_point),
            std::max(hit->distance - kSlack, 0.0f), ignore))
        return std::nullopt;
    return hit;
}

}
