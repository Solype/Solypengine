#pragma once

#include "Components.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <cstddef>
#include <string_view>

namespace tactical {

// What bullets hit of a player: capsules on the bones of its model
// (models/make_player.py, AppearanceSystem), worked out from its stance
// alone, so that a dedicated server, which has no model, has them too.
// The joints are those make_player.py prints, standing or crouched, at the hip
// or aiming, with the rifle, then
// turned as AppearanceSystem turns its back: the lean at the abdomen, a
// third of the pitch at each of the abdomen, torso and chest. The friends
// test checks every joint against the model's bones in many poses.
// shortcut: the legs and arms as standing still; walking, running or
// reloading moves them a little off. Animate them here if that matters.
namespace joint {
enum : std::size_t {
    Abdomen, Torso, Chest, Neck, Head,
    UpperArmL, LowerArmL, WristL, UpperArmR, LowerArmR, WristR,
    UpperLegL, LowerLegL, FootL, UpperLegR, LowerLegR, FootR,
    kCount
};
// The model's bones, in the same order. The head's joint is its middle,
// 11.4 up the Head bone.
inline constexpr std::array<std::string_view, kCount> kBones = {
    "Abdomen", "Torso", "Chest", "Neck", "Head",
    "UpperArm.L", "LowerArm.L", "Wrist.L", "UpperArm.R", "LowerArm.R", "Wrist.R",
    "UpperLeg.L", "LowerLeg.L", "Foot.L", "UpperLeg.R", "LowerLeg.R", "Foot.R",
};
// From the feet: x to its right, y ahead, z up.
inline constexpr std::array<glm::vec3, kCount> kStanding = { {
    { -1, 4, 95 }, { -1, 4, 111 }, { 1, 6, 132 }, { 2, 8, 144 }, { 3, 10, 163 },
    { -9, 18, 138 }, { -4, 32, 128 }, { 9, 51, 125 }, { 14, -1, 138 }, { 23, 4, 123 }, { 14, 25, 124 },
    { -11, -1, 91 }, { -21, 1, 50 }, { -12, -11, 2 }, { 10, 10, 91 }, { 7, 26, 52 }, { 7, 24, 2 },
} };
inline constexpr std::array<glm::vec3, kCount> kCrouched = { {
    { -1, -8, 55 }, { -1, -2, 70 }, { 2, 12, 86 }, { 6, 21, 94 }, { 9, 28, 111 },
    { -6, 26, 86 }, { -1, 40, 76 }, { 9, 60, 70 }, { 17, 9, 92 }, { 23, 15, 77 }, { 14, 35, 69 },
    { -11, -13, 52 }, { -24, 27, 48 }, { -14, 10, 2 }, { 10, -2, 52 }, { 22, 36, 39 }, { 9, 5, 2 },
} };
// Aiming, from Head to WristR: the rest doesn't move.
inline constexpr std::array<glm::vec3, 7> kStandingAimed = { {
    { 5, 12, 162 }, { -9, 18, 138 }, { -6, 35, 135 }, { 4, 54, 145 }, { 14, -1, 138 }, { 20, 14, 130 }, { 9, 28, 144 },
} };
inline constexpr std::array<glm::vec3, 7> kCrouchedAimed = { {
    { 11, 29, 110 }, { -6, 26, 86 }, { 0, 43, 87 }, { 9, 63, 93 }, { 17, 9, 92 }, { 25, 20, 81 }, { 14, 38, 92 },
} };
}

// In the world, from where its feet are.
inline std::array<glm::vec3, joint::kCount> joints_of(Stance const& stance, glm::vec3 feet)
{
    using namespace joint;
    std::array<glm::vec3, kCount> rest{};
    for (std::size_t i = 0; i < kCount; ++i)
        rest[i] = glm::mix(kStanding[i], kCrouched[i], stance.crouch);
    for (std::size_t i = 0; i < kStandingAimed.size(); ++i)
        rest[Head + i] = glm::mix(rest[Head + i], glm::mix(kStandingAimed[i], kCrouchedAimed[i], stance.crouch), stance.aim);
    // Each turn after those under it: the top of the back to the right,
    // then forward.
    glm::quat const pitch = glm::angleAxis(-glm::radians(stance.pitch) / 3.0f, glm::vec3(1.0f, 0.0f, 0.0f));
    glm::quat const abdomen = pitch * glm::angleAxis(stance.lean * kLeanAngle, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::quat const torso = pitch * abdomen;
    glm::quat const chest = pitch * torso;
    std::array<glm::vec3, kCount> at = rest;
    at[Torso] = rest[Abdomen] + abdomen * (rest[Torso] - rest[Abdomen]);
    at[Chest] = at[Torso] + torso * (rest[Chest] - rest[Torso]);
    for (std::size_t const above : { Neck, Head, UpperArmL, LowerArmL, WristL, UpperArmR, LowerArmR, WristR })
        at[above] = at[Chest] + chest * (rest[above] - rest[Chest]);

    glm::vec2 const ahead = glm::length(stance.ahead) > 0.0f ? stance.ahead : glm::vec2(0.0f, 1.0f);
    glm::vec3 const forward(ahead, 0.0f);
    glm::vec3 const right(-ahead.y, ahead.x, 0.0f);
    for (glm::vec3& point : at)
        point = feet + right * point.x + forward * point.y + glm::vec3(0.0f, 0.0f, point.z);
    return at;
}

struct Capsule {
    glm::vec3 from;
    glm::vec3 to;
    float radius;
    BodyPart part;
};
inline constexpr std::size_t kCapsules = 15;

inline std::array<Capsule, kCapsules> capsules_of(Stance const& stance, glm::vec3 feet)
{
    using namespace joint;
    auto const j = joints_of(stance, feet);
    glm::vec3 const up_head = glm::normalize(j[Head] - j[Neck]);
    return { {
        { j[UpperLegL], j[LowerLegL], 9.0f, BodyPart::Leg },
        { j[LowerLegL], j[FootL], 7.0f, BodyPart::Leg },
        { j[UpperLegR], j[LowerLegR], 9.0f, BodyPart::Leg },
        { j[LowerLegR], j[FootR], 7.0f, BodyPart::Leg },
        { j[UpperLegL], j[UpperLegR], 12.0f, BodyPart::Torso },
        { j[Abdomen], j[Chest], 15.0f, BodyPart::Torso },
        { j[Chest], j[Neck], 9.0f, BodyPart::Torso },
        { j[UpperArmL], j[UpperArmR], 8.0f, BodyPart::Torso },
        { j[UpperArmL], j[LowerArmL], 6.0f, BodyPart::Arm },
        { j[LowerArmL], j[WristL], 5.0f, BodyPart::Arm },
        { j[UpperArmR], j[LowerArmR], 6.0f, BodyPart::Arm },
        { j[LowerArmR], j[WristR], 5.0f, BodyPart::Arm },
        { j[Head] - up_head * 4.0f, j[Head] + up_head * 6.0f, 12.0f, BodyPart::Head },
        { j[Neck], j[Head] - up_head * 4.0f, 6.0f, BodyPart::Torso },
        { j[Abdomen], (j[UpperLegL] + j[UpperLegR]) * 0.5f, 13.0f, BodyPart::Torso },
    } };
}

// Where a bullet from there passes through a player, from its feet, and in
// which part.
struct Passing {
    glm::vec3 point;
    BodyPart part;
};
inline std::optional<Passing> pass_through(Stance const& stance, glm::vec3 feet, glm::vec3 from, glm::vec3 direction)
{
    glm::vec3 const way = glm::normalize(direction);
    std::optional<Passing> nearest;
    float closest = 0.0f;
    // Where the shot comes closest to each bone, the nearest one it passes in.
    for (Capsule const& capsule : capsules_of(stance, feet)) {
        glm::vec3 const bone = capsule.to - capsule.from;
        float const length = glm::length(bone);
        glm::vec3 const axis = length > 0.0f ? bone / length : glm::vec3(0.0f, 0.0f, 1.0f);
        glm::vec3 const w = from - capsule.from;
        float const b = glm::dot(way, axis);
        float const parallel = 1.0f - b * b;
        float const along = parallel < 1e-4f ? 0.0f : std::clamp((glm::dot(axis, w) - b * glm::dot(way, w)) / parallel, 0.0f, length);
        glm::vec3 const point = capsule.from + axis * along;
        float const ahead = glm::dot(point - from, way);
        float const off = glm::length(from + way * ahead - point);
        if (ahead <= 0.0f || off >= capsule.radius || (nearest && ahead >= closest))
            continue;
        closest = ahead;
        nearest = Passing{ from + way * ahead - feet, capsule.part };
    }
    return nearest;
}

}
