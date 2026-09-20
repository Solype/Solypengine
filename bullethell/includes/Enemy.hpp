#pragma once

namespace bullethell {

// One hit from a PlayerBullet kills it outright — no hp field, simplest
// thing that reads as "bullet hell" without extra bookkeeping.
struct Enemy {
    float shoot_timer = 0.0f;
};

}
