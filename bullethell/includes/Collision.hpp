#pragma once

#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include <cstdint>

// Who touches whom, as physics::Collider3D::channels bits: two colliders
// only interact when they share a bit, so each bit is a group of things
// that meet.
namespace bullethell::channel {
// Bodies that bump into each other: floor, scenery, player, live robots.
inline constexpr std::uint32_t kSolid = 1u << 0;
// What the player's bullets hit: robots and scenery.
inline constexpr std::uint32_t kPlayerShots = 1u << 1;
// What robots' bullets hit: the player and scenery.
inline constexpr std::uint32_t kEnemyShots = 1u << 2;
// Dying robots: still fall and rest on the floor and scenery, but walk-
// through for everyone else.
inline constexpr std::uint32_t kDebris = 1u << 3;

inline constexpr std::uint32_t kScenery = kSolid | kPlayerShots | kEnemyShots | kDebris;
}

namespace bullethell {

// A bullet: a small trigger sphere flying straight at a fixed speed —
// kinematic, so gravity leaves it alone and nothing pushes it; it only
// reports what it touches (physics::Contact3DEvent). `speed` along the
// already-normalized `direction`.
inline physics::Collider3D bullet_collider(std::uint32_t channels)
{
    physics::Collider3D collider = physics::Collider3D::sphere(4.0f);
    collider.offset = { 0.0f, 0.0f, 4.0f };
    collider.is_trigger = true;
    collider.channels = channels;
    return collider;
}

inline physics::RigidBody3D bullet_body(glm::vec3 direction, float speed)
{
    physics::RigidBody3D body;
    body.type = physics::RigidBody3D::Type::Kinematic;
    body.linear_velocity = direction * speed;
    return body;
}

// Height bullets fly at (their Transform z; the sphere sits on it): about
// mid-height of the player cube and of a robot.
inline constexpr float kBulletHeight = 6.0f;

}
