#pragma once

#include "ecs/Declare.hpp"
#include <glm/glm.hpp>

namespace bullethell {

// One hit from a PlayerBullet kills it outright — no hp field, simplest
// thing that reads as "bullet hell" without extra bookkeeping.
COMPONENT(Enemy) {
    FIELD(float, shoot_timer, 0.0f, step(0.01f))
    // Set by EnemyLandingSystem on touchdown: a robot still dropping in
    // doesn't chase or shoot.
    FIELD(bool, landed, false)
};

// Added by PlayerBulletHitSystem on the killing hit (which also moves the
// enemy's collider to channel::kDebris, so the corpse still falls and
// rests on the floor but can't be hit or hurt anyone). The enemy
// stays in the scene while its death animation plays, then
// EnemyDeathSystem deletes it. `started` flips once that system has
// stopped it and switched it to the death clip.
COMPONENT(Dying) {
    FIELD(float, remaining, 0.0f, step(0.01f))
    READ_ONLY_FIELD(bool, started, false)
};

// The enemy's look: raylib's example robot (CC0), shipped as
// ./games/Robot.glb. Clip indices are its animation order in the file.
namespace robot {
inline constexpr char const *kModelPath = "./games/Robot.glb";
// 4.54 units tall with its origin at its feet -> ~23 units, about the size
// of the old 20-unit enemy cubes.
inline constexpr float kScale = 5.0f;
// glTF characters face +Z; the entity's forward comes out as model -Z
// (see components3d::MeshRenderer), so turn it around.
inline constexpr glm::vec3 kRotation{ 0.0f, 180.0f, 0.0f };
// Its physics body: a box around it, from its feet (the entity's origin).
inline constexpr glm::vec3 kHalfExtents{ 7.0f, 7.0f, 11.5f };

inline constexpr int kClipDeath = 1;
inline constexpr int kClipJump = 3;
inline constexpr int kClipPunch = 5;
inline constexpr int kClipWalking = 10;

// Clip lengths, in seconds (frame counts in the file / raylib's ~58.8
// baked frames per second).
inline constexpr float kPunchDuration = 0.85f;
inline constexpr float kDeathDuration = 0.97f;
}

// A killed enemy plays its death clip while it dissolves (a custom shader,
// see EnemyDeathSystem): the dissolve starts partway into the clip and
// finishes as the corpse is removed.
inline constexpr float kDissolveDelay = 0.4f;
inline constexpr float kCorpseDuration = 1.6f;

}
