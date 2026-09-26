#pragma once

#include "graphics/Color.hpp"

namespace bullethell {

// The player's hit points. After each hit, `invulnerable_timer` counts
// down during which further hits are ignored (and the player blinks — see
// PlayerHitSystem), so one burst of bullets costs one point, not five.
struct Health {
    int current = 5;
    int max = 5;
    float invulnerable_timer = 0.0f;
};

inline constexpr float kInvulnerabilityDuration = 1.2f;

// The player cube's normal color — PlayerHitSystem restores it after
// blinking, and uses it as the base every frame.
inline const renderer::Color kPlayerColor = renderer::Color::from_rgba8(0, 255, 255);

}
