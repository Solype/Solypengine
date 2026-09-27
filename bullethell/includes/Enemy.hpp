#pragma once

#include <glm/glm.hpp>

namespace bullethell {

// One hit from a PlayerBullet kills it outright — no hp field, simplest
// thing that reads as "bullet hell" without extra bookkeeping.
struct Enemy {
    float shoot_timer = 0.0f;
};

// Added by PlayerBulletHitSystem on the killing hit (which also strips the
// enemy's collider, so the corpse can't be hit or hurt anyone). The enemy
// stays in the scene while its death animation plays, then
// EnemyDeathSystem deletes it. `started` flips once that system has
// stopped it and switched it to the death clip.
struct Dying {
    float remaining = 0.0f;
    bool started = false;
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

inline constexpr int kClipDeath = 1;
inline constexpr int kClipJump = 3;
inline constexpr int kClipPunch = 5;
inline constexpr int kClipWalking = 10;

// Clip lengths, in seconds (frame counts in the file / raylib's ~58.8
// baked frames per second).
inline constexpr float kPunchDuration = 0.85f;
inline constexpr float kDeathDuration = 0.97f;
}

// How long a killed enemy lingers: its death clip, plus a short beat
// holding the last frame on the ground.
inline constexpr float kCorpseDuration = robot::kDeathDuration + 0.5f;

}
