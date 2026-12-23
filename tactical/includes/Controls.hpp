#pragma once

#include "input/InputBindings.hpp"
#include "input/PlayerInput.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <numbers>

// What the bits and axes of the player's input::PlayerInput mean.
namespace tactical::controls {

inline constexpr std::uint32_t kForward = 1u << 0;
inline constexpr std::uint32_t kBack = 1u << 1;
inline constexpr std::uint32_t kLeft = 1u << 2;
inline constexpr std::uint32_t kRight = 1u << 3;
inline constexpr std::uint32_t kJump = 1u << 4;
inline constexpr std::uint32_t kWalk = 1u << 5;
inline constexpr std::uint32_t kFire = 1u << 6;
inline constexpr std::uint32_t kAim = 1u << 7;
inline constexpr std::uint32_t kReload = 1u << 8;
inline constexpr std::uint32_t kCharge = 1u << 9;
inline constexpr std::uint32_t kCrouch = 1u << 10;
inline constexpr std::uint32_t kLeanLeft = 1u << 11;
inline constexpr std::uint32_t kMelee = 1u << 12;
inline constexpr std::uint32_t kLeanRight = 1u << 13;
inline constexpr std::uint32_t kSprint = 1u << 14;
inline constexpr std::uint32_t kPrimary = 1u << 15;
inline constexpr std::uint32_t kSecondary = 1u << 16;

// Radians on the ground, forward = (cos, sin). At first toward -y.
inline constexpr std::size_t kYawAxis = 0;
inline constexpr float kStartYaw = -std::numbers::pi_v<float> / 2.0f;
// Degrees, downward (components3d::Camera::pitch).
inline constexpr std::size_t kPitchAxis = 1;
inline constexpr float kMaxPitch = 85.0f;

// How far the view turns with the mouse, for each pixel: radians, degrees.
inline constexpr float kYawSpeed = 0.0022f;
inline constexpr float kPitchSpeed = 0.126f;
// Times that, down the sights of the rifle; as much less as another one zooms
// more.
inline constexpr float kAimedSpeed = 0.5f;
inline constexpr float kAimedFov = 48.0f;

// `aim`: from 0, at the hip, to 1. `fov`: down the sights, degrees.
inline std::vector<input::InputBindings::Axis> look_axes(float aim, float fov = kAimedFov)
{
    float const speed = 1.0f + (kAimedSpeed * fov / kAimedFov - 1.0f) * aim;
    return {
        { input::InputBindings::MouseAxis::MotionX, kYawAxis, kYawSpeed * speed },
        { input::InputBindings::MouseAxis::MotionY, kPitchAxis, kPitchSpeed * speed },
    };
}

// The keys are named after where they are on a QWERTY keyboard: ZQSD.
inline input::InputBindings bindings()
{
    input::InputBindings bindings;
    bindings.keys = {
        { input::KeyCode::W, kForward },
        { input::KeyCode::S, kBack },
        { input::KeyCode::A, kLeft },
        { input::KeyCode::D, kRight },
        { input::KeyCode::E, kJump },
        { input::KeyCode::LeftShift, kSprint },
        { input::KeyCode::Q, kWalk },
        { input::KeyCode::R, kReload },
        { input::KeyCode::F, kCharge },
        { input::KeyCode::Fn, kCrouch },
        // For the keyboards that don't send Fn.
        { input::KeyCode::LeftControl, kCrouch },
        { input::KeyCode::C, kCrouch },
        { input::KeyCode::LeftAlt, kLeanLeft },
        { input::KeyCode::Space, kLeanRight },
        { input::KeyCode::V, kMelee },
        { input::KeyCode::Num1, kPrimary },
        { input::KeyCode::Num2, kSecondary },
    };
    bindings.toggles = kWalk;
    bindings.mouse_buttons = { { input::MouseButton::Left, kFire }, { input::MouseButton::Right, kAim } };
    bindings.mouse_axes = look_axes(0.0f);
    bindings.axis_ranges[kPitchAxis] = { -kMaxPitch, kMaxPitch };
    return bindings;
}

inline glm::vec3 look_direction(input::PlayerInput const& input)
{
    float const yaw = input.axes[kYawAxis];
    float const pitch = glm::radians(input.axes[kPitchAxis]);
    return { std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), -std::sin(pitch) };
}
// What turns an entity's forward (-y) there.
inline glm::quat look_rotation(input::PlayerInput const& input)
{
    return glm::angleAxis(input.axes[kYawAxis] + std::numbers::pi_v<float> / 2.0f, glm::vec3(0.0f, 0.0f, 1.0f))
        * glm::angleAxis(glm::radians(input.axes[kPitchAxis]), glm::vec3(1.0f, 0.0f, 0.0f));
}

}
