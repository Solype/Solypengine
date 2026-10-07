#pragma once

#include "input/InputBindings.hpp"
#include <cstddef>
#include <cstdint>
#include <numbers>

// What each bit of the player's input::PlayerInput::buttons means, and
// where its aim starts. The engine fills it from the keyboard and mouse
// (see bindings() below), PlayerControlSystem acts on it.
namespace bullethell::controls {

inline constexpr std::uint32_t kForward = 1u << 0;
inline constexpr std::uint32_t kBack = 1u << 1;
inline constexpr std::uint32_t kLeft = 1u << 2;
inline constexpr std::uint32_t kRight = 1u << 3;
inline constexpr std::uint32_t kJump = 1u << 4;
inline constexpr std::uint32_t kFire = 1u << 5;

// PlayerInput::axes this game uses.
// Yaw: facing angle in radians in gameplay (x, y) space, forward = (cos,
// sin). Starts at -90° so forward is (0, -1) — the same direction Z moved
// in back when controls were screen-relative.
inline constexpr std::size_t kYawAxis = 0;
inline constexpr float kStartYaw = -std::numbers::pi_v<float> / 2.0f;

// Pitch: the camera's tilt in degrees (components3d::Camera::pitch), from
// nearly level with the ground to nearly overhead.
inline constexpr std::size_t kPitchAxis = 1;
inline constexpr float kStartPitch = 41.0f;
inline constexpr float kMinPitch = 12.0f;
inline constexpr float kMaxPitch = 75.0f;

// ZQSD (W/A/S/D are physical positions), Space, left click; the mouse
// turns (radians per pixel) and tilts the camera (degrees per pixel).
// Increasing yaw turns forward toward screen-right (see
// PlayerControlSystem), so moving the mouse right turns right; mouse down
// looks further down: the camera rises behind.
inline input::InputBindings bindings()
{
    input::InputBindings bindings;
    bindings.keys = {
        { input::KeyCode::W, kForward },
        { input::KeyCode::S, kBack },
        { input::KeyCode::A, kLeft },
        { input::KeyCode::D, kRight },
        { input::KeyCode::Space, kJump },
    };
    bindings.mouse_buttons = { { input::MouseButton::Left, kFire } };
    bindings.mouse_axes = {
        { input::InputBindings::MouseAxis::MotionX, kYawAxis, 0.003f },
        { input::InputBindings::MouseAxis::MotionY, kPitchAxis, 0.15f },
    };
    bindings.axis_ranges[kPitchAxis] = { kMinPitch, kMaxPitch };
    // GameFlowSystem turns it on while Playing.
    bindings.enabled = false;
    return bindings;
}

}
