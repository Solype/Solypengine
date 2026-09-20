#pragma once

#include <glm/glm.hpp>

namespace bullethell {

// Separate types (not one Bullet + an "owner" flag) so collision-handling
// systems can tell player and enemy bullets apart just from which
// component list they declare, the same way every other pair-filter in
// this engine works.
struct PlayerBullet {
    glm::vec2 velocity{0.0f, 0.0f};
};

struct EnemyBullet {
    glm::vec2 velocity{0.0f, 0.0f};
};

}
