#pragma once

#include "ecs/Declare.hpp"
#include "ecs/Entity.hpp"
#include <cstdint>
#include <glm/glm.hpp>

namespace tactical {

// physics::Collider3D::channels: two colliders meet if they share one.
namespace channel {
inline constexpr std::uint32_t kSolid = 1u << 0;  // stops people and crates
inline constexpr std::uint32_t kDebris = 1u << 1; // stops debris
inline constexpr std::uint32_t kShot = 1u << 2;   // stops bullets (walls aside: Building::trace)
inline constexpr std::uint32_t kHitbox = 1u << 3; // a part of somebody, for bullets
}

// Goes away with the building, see build_level.
COMPONENT(LevelPiece) {
};

// Gone when it runs out.
COMPONENT(Lifetime) {
    FIELD(float, left, 1.0f)
};

COMPONENT(Weapon) {
    static constexpr int kMagazine = 30;

    FIELD(int, ammo, kMagazine)
    FIELD(int, charges, 3)
    READ_ONLY_FIELD(float, cooldown, 0.0f)
    // Seconds left. 0: not reloading.
    READ_ONLY_FIELD(float, reloading, 0.0f)
    // 0: at the hip, 1: down the sights.
    READ_ONLY_FIELD(float, aim, 0.0f)
    // How far the last shots pushed it back.
    READ_ONLY_FIELD(float, kick, 0.0f)
    // Pulled back for what is right in front, 0 to 1.
    READ_ONLY_FIELD(float, tucked, 0.0f)
};

// The weapon as seen, in front of the camera.
COMPONENT(WeaponModel) {
};

// A charge stuck on a wall.
COMPONENT(Charge) {
    FIELD(float, left, 1.5f)
    glm::ivec3 block{ 0 };
    glm::vec3 normal{ 0.0f };
};

// A robot to bring down.
COMPONENT(Target) {
    FIELD(float, health, 100.0f)
    READ_ONLY_FIELD(bool, down, false)
    // Hit in the legs: it sits.
    READ_ONLY_FIELD(bool, crippled, false)
    // Seconds left to its start when hit, and which way it was pushed.
    float flinch = 0.0f;
    glm::vec3 push{ 0.0f };
};

enum class BodyPart { Head, Torso, Arm, Leg };

// On an entity attached to a bone of `target`.
COMPONENT(Hitbox) {
    ENUM_FIELD(BodyPart, part, BodyPart::Torso, "Head", "Torso", "Arm", "Leg")
    ecs::entity target{ 0, 0 };
};

// Hidden when aiming down the sights.
COMPONENT(Crosshair) {
};

inline float damage_to(BodyPart part)
{
    switch (part) {
        case BodyPart::Head: return 100.0f;
        case BodyPart::Torso: return 40.0f;
        case BodyPart::Leg: return 25.0f;
        case BodyPart::Arm: break;
    }
    return 20.0f;
}

}
