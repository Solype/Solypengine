#pragma once

#include "components/GlobalTransform.hpp"
#include "graphics/components3d.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <optional>

namespace renderer {

// Gameplay space (x, y on the ground, z = altitude) <-> render space (x, y
// up, z): swaps y and z, so it is its own inverse.
inline glm::vec3 swap_yz(glm::vec3 v)
{
    return { v.x, v.z, v.y };
}

// Where a point of the world lands on a picture, see CameraView.
struct ScreenPoint {
    // Pixels, origin top-left, y down.
    glm::vec2 position{ 0.0f };
    // Along the view direction (what the near/far planes clip on).
    float depth = 0.0f;
    // Straight-line distance from the eye.
    float distance = 0.0f;
};

// What a 3D camera sees, on a picture of width x height pixels: built by
// camera_view() below from a components3d::Camera, by both renderers the
// same way, so their pictures line up.
//
// Also a resource: the render system writes the screen camera's own every
// frame (active = false while there is no 3D camera), in WindowInfo
// pixels. Game systems read it to put 2D things over 3D ones
// (world_to_screen, what components2d::WorldAnchor does) or to find what
// is under the mouse (screen_to_direction). It describes the last frame
// drawn.
struct CameraView {
    bool active = false;

    // Render space (see swap_yz), unit vectors for the three directions.
    glm::vec3 eye{ 0.0f };
    glm::vec3 target{ 0.0f, 0.0f, -1.0f };
    glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
    glm::vec3 right{ 1.0f, 0.0f, 0.0f };
    glm::vec3 up{ 0.0f, 1.0f, 0.0f };

    float fov = 60.0f; // vertical, degrees
    float near_plane = 0.5f;
    float far_plane = 1500.0f;
    float width = 0.0f;
    float height = 0.0f;

    // The eye, in gameplay space.
    glm::vec3 eye_position() const { return swap_yz(eye); }

    // Where `gameplay_point` appears on the picture; nothing when it's
    // behind the eye or closer than the near plane. Off the picture
    // (outside [0, width] x [0, height]) is still returned.
    std::optional<ScreenPoint> world_to_screen(glm::vec3 gameplay_point) const
    {
        glm::vec3 const relative = swap_yz(gameplay_point) - eye;
        float const depth = glm::dot(relative, forward);
        if (!active || depth < near_plane || height <= 0.0f)
            return std::nullopt;
        float const tan_half = std::tan(glm::radians(fov) * 0.5f);
        float const aspect = width / height;
        ScreenPoint point;
        point.position.x = (glm::dot(relative, right) / (depth * tan_half * aspect) * 0.5f + 0.5f) * width;
        point.position.y = (0.5f - glm::dot(relative, up) / (depth * tan_half) * 0.5f) * height;
        point.depth = depth;
        point.distance = glm::length(relative);
        return point;
    }

    // The direction (gameplay space, unit length) of the ray leaving the
    // eye through pixel `screen_point`: what's under the mouse is the
    // first thing along eye_position() + t * direction.
    glm::vec3 screen_to_direction(glm::vec2 screen_point) const
    {
        float const tan_half = std::tan(glm::radians(fov) * 0.5f);
        float const aspect = height > 0.0f ? width / height : 1.0f;
        float const nx = (screen_point.x / std::max(width, 1.0f) - 0.5f) * 2.0f * tan_half * aspect;
        float const ny = (0.5f - screen_point.y / std::max(height, 1.0f)) * 2.0f * tan_half;
        return swap_yz(glm::normalize(forward + right * nx + up * ny));
    }
};

// The view `camera` gives from the entity at `global`, on a width x height
// picture: orbiting the entity's ground position (distance > 0), or
// first-person from its position (distance 0) — see components3d::Camera.
inline CameraView camera_view(components3d::Camera const& camera, ecs::GlobalTransform const& global,
    float width, float height)
{
    CameraView view;
    view.active = true;
    view.fov = camera.fov;
    view.near_plane = camera.near_plane;
    view.far_plane = camera.far_plane;
    view.width = width;
    view.height = height;

    // The way the entity faces: -local Y (see e.g. bullethell's
    // PlayerControlSystem), on the ground plane.
    glm::vec2 facing = -glm::vec2(global.matrix[1]);
    facing = glm::length(facing) > 1e-6f ? glm::normalize(facing) : glm::vec2{ 0.0f, -1.0f };
    glm::vec3 const forward{ facing.x, 0.0f, facing.y };

    float const pitch = glm::radians(std::clamp(camera.pitch, -89.0f, 89.0f));
    Vec3 const pos = global.get_position();
    if (camera.distance > 0.0f) {
        glm::vec3 const look_at{ pos.x, 0.0f, pos.y };
        float const back = std::cos(pitch) * camera.distance;
        view.eye = look_at - forward * back + glm::vec3{ 0.0f, std::sin(pitch) * camera.distance, 0.0f };
        view.target = look_at;
    } else {
        view.eye = swap_yz(pos);
        view.target = view.eye + forward * std::cos(pitch) - glm::vec3{ 0.0f, std::sin(pitch), 0.0f };
    }

    view.forward = glm::normalize(view.target - view.eye);
    view.right = glm::normalize(glm::cross(view.forward, glm::vec3{ 0.0f, 1.0f, 0.0f }));
    view.up = glm::cross(view.right, view.forward);
    if (camera.roll != 0.0f) {
        float const roll = glm::radians(camera.roll);
        glm::vec3 const up = view.up * std::cos(roll) + view.right * std::sin(roll);
        view.right = view.right * std::cos(roll) - view.up * std::sin(roll);
        view.up = up;
    }
    return view;
}

}
