#pragma once

#include "graphics/CameraView.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace editor {

// The editor's own camera, flying anywhere: nothing of it is in the game.
// Positions are in gameplay space (z up).
class FreeCamera {
public:
    static constexpr float kFov = 60.0f;
    static constexpr float kNear = 0.5f;
    static constexpr float kFar = 6000.0f;

    // Starts from what another camera sees.
    void match(renderer::CameraView const& view)
    {
        _position = view.eye_position();
        _yaw = std::atan2(view.forward.x, -view.forward.z);
        _pitch = std::asin(std::clamp(view.forward.y, -1.0f, 1.0f));
    }

    // `pixels` the mouse moved (right and down are positive).
    void look(glm::vec2 pixels)
    {
        constexpr float kRadiansPerPixel = 0.004f;
        _yaw += pixels.x * kRadiansPerPixel;
        _pitch = std::clamp(_pitch - pixels.y * kRadiansPerPixel, -kMaxPitch, kMaxPitch);
    }

    // World units to the right, forward, and straight up.
    void move(float right, float forward, float up)
    {
        renderer::CameraView const v = view(1.0f, 1.0f);
        _position += renderer::swap_yz(v.right * right + v.forward * forward);
        _position.z += up;
    }

    // Slides with the picture, as if the world were held by the mouse:
    // `distance` away from the eye, it follows the cursor.
    void pan(glm::vec2 pixels, float picture_height, float distance)
    {
        float const per_pixel = 2.0f * distance * std::tan(glm::radians(kFov) * 0.5f) / std::max(picture_height, 1.0f);
        renderer::CameraView const v = view(1.0f, 1.0f);
        _position += renderer::swap_yz(-v.right * pixels.x * per_pixel + v.up * pixels.y * per_pixel);
    }

    // Backs off from `center`, same direction, until a ball of `radius`
    // around it fits.
    void focus(glm::vec3 center, float radius)
    {
        float const distance = std::max(radius, 5.0f) * 2.5f / std::tan(glm::radians(kFov) * 0.5f) * 0.5f;
        _position = center - renderer::swap_yz(view(1.0f, 1.0f).forward) * distance;
    }

    glm::vec3 position() const { return _position; }

    renderer::CameraView view(float width, float height) const
    {
        renderer::CameraView v;
        v.active = true;
        v.fov = kFov;
        v.near_plane = kNear;
        v.far_plane = kFar;
        v.width = width;
        v.height = height;
        v.eye = renderer::swap_yz(_position);
        v.forward = { std::cos(_pitch) * std::sin(_yaw), std::sin(_pitch), -std::cos(_pitch) * std::cos(_yaw) };
        v.right = glm::normalize(glm::cross(v.forward, glm::vec3{ 0.0f, 1.0f, 0.0f }));
        v.up = glm::cross(v.right, v.forward);
        // Where it meets the ground, not too far: what the renderer centers
        // shadows and infinite floors on.
        constexpr float kReach = 500.0f;
        float const to_ground = v.forward.y < -1.0e-3f ? -v.eye.y / v.forward.y : kReach;
        v.target = v.eye + v.forward * std::clamp(to_ground, 1.0f, kReach);
        return v;
    }

private:
    // Short of straight up or down, where "right" isn't defined.
    static constexpr float kMaxPitch = 1.55f;

    glm::vec3 _position{ 0.0f, 300.0f, 200.0f };
    float _yaw = 0.0f; // 0: toward gameplay -y, positive to the right
    float _pitch = -0.5f;
};

}
