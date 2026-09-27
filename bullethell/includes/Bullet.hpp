#pragma once

namespace bullethell {

// Empty tags — motion is the engine's (a kinematic physics::RigidBody3D,
// see Collision.hpp's bullet_body), so these exist purely so hit systems
// can tell player and enemy bullets apart just from which component list
// they declare, the same way every other pair-filter in this engine
// works.
struct PlayerBullet {};

struct EnemyBullet {};

}
