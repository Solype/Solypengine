#pragma once

namespace bullethell {

// Empty tags — motion is engine-native now (physics::Velocity +
// MovementSystem), so these exist purely so collision-handling systems
// can tell player and enemy bullets apart just from which component list
// they declare, the same way every other pair-filter in this engine
// works.
struct PlayerBullet {};

struct EnemyBullet {};

}
