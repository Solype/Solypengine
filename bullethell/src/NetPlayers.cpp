#include "NetPlayers.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "components/Collider3D.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "net/NetworkSystems.hpp"
#include <array>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <numbers>
#include <vector>

namespace bullethell {

bool simulates_world(ecs::registry& reg)
{
    auto network = reg.resource<net::Network>();
    return !network.is_valid() || network->mode() != net::Mode::Client;
}

bool is_server(ecs::registry& reg)
{
    auto network = reg.resource<net::Network>();
    return network.is_valid() && network->mode() == net::Mode::Server;
}

bool is_client(ecs::registry& reg)
{
    auto network = reg.resource<net::Network>();
    return network.is_valid() && network->mode() == net::Mode::Client;
}

// One color per client id (the host keeps the local player's cyan).
renderer::Color player_color(net::ClientId client)
{
    static std::array<renderer::Color, 6> const kColors {
        renderer::Color::from_rgba8(255, 170, 40),
        renderer::Color::from_rgba8(240, 80, 200),
        renderer::Color::from_rgba8(140, 230, 70),
        renderer::Color::from_rgba8(250, 240, 90),
        renderer::Color::from_rgba8(150, 120, 255),
        renderer::Color::from_rgba8(255, 90, 90),
    };
    if (client == 0)
        return renderer::Color::from_rgba8(0, 255, 255);
    return kColors[(client - 1) % kColors.size()];
}

Vec3 spawn_point(net::ClientId client)
{
    if (client == 0)
        return { 0.0f, 0.0f, 0.0f };
    float const angle = static_cast<float>(client) * 2.0f * std::numbers::pi_v<float> / 6.0f;
    return { 70.0f * std::cos(angle), 70.0f * std::sin(angle), 0.0f };
}

glm::vec2 drive_player(ecs::Transform& transform, physics::RigidBody3D& body, input::PlayerInput const& input)
{
    constexpr float kSpeed = 220.0f;
    // Straight up; ~75 units high under the default gravity.
    constexpr float kJumpSpeed = 380.0f;

    // forward is where the camera looks (it sits behind this facing);
    // right is screen-right for that camera — the renderer maps gameplay
    // (x, y) onto its (x, z) ground plane with Y up, where screen-right
    // is cross(forward, up), which comes back out as (-forward.y,
    // forward.x) in gameplay space.
    float const yaw = input.axes[controls::kYawAxis];
    glm::vec2 const forward { std::cos(yaw), std::sin(yaw) };
    glm::vec2 const right { -forward.y, forward.x };

    glm::vec2 move { 0.0f, 0.0f };
    if (input.held(controls::kForward)) move += forward;
    if (input.held(controls::kBack)) move -= forward;
    if (input.held(controls::kRight)) move += right;
    if (input.held(controls::kLeft)) move -= right;
    if (glm::length(move) > 0.0f)
        move = glm::normalize(move) * kSpeed;
    float vertical = body.linear_velocity.z;
    if (input.just_pressed(controls::kJump) && body.grounded)
        vertical = kJumpSpeed;
    body.linear_velocity = { move.x, move.y, vertical };

    // Face forward. Built the way the renderer's third-person camera
    // reads it back (forward == -local Y after rotation), so the camera
    // ends up exactly behind it.
    float const angle = glm::degrees(std::atan2(forward.y, forward.x)) + 90.0f;
    transform.set_local_rotation(glm::angleAxis(glm::radians(angle), Vec3 { 0.0f, 0.0f, 1.0f }));
    return forward;
}

void fire_player_bullet(ecs::Command& command, Vec3 position, glm::vec2 forward)
{
    // From the barrel's tip, not the player's center, at the player's own
    // height (it may be mid-jump).
    constexpr float kMuzzleDistance = 18.0f;
    ecs::Transform transform;
    transform.set_local_position({
        position.x + forward.x * kMuzzleDistance,
        position.y + forward.y * kMuzzleDistance,
        position.z + kBulletHeight });

    command.create_entity(
        ecs::GlobalTransform {},
        std::move(transform),
        PlayerBullet {},
        components3d::Sphere3D { 4.0f, renderer::Color::White },
        // Small and quick: doesn't hide markers nor block picking.
        components3d::NotOccluding {},
        bullet_collider(channel::kPlayerShots),
        bullet_body(glm::vec3 { forward, 0.0f }, 500.0f));
}

}
