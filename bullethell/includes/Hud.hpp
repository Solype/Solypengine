#pragma once

#include "GameFlow.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include <array>

// What HudSystem and DebugOverlaySystem write into, created once by on_init.
namespace bullethell {

// The health bar, in pixels.
inline constexpr float kHealthBarLeft = 60.0f;
inline constexpr float kHealthBarTop = 54.0f;
inline constexpr float kHealthBarWidth = 200.0f;
inline constexpr float kHealthBarHeight = 18.0f;

struct HudEntities {
    ecs::entity stats;
    ecs::entity health_label;
    ecs::entity health_back;
    ecs::entity health_fill;
    ecs::entity controls;
    ecs::entity backdrop;
    ecs::entity title;
    ecs::entity subtitle;
    std::array<ecs::entity, kMaxMenuEntries> entries;
    ecs::entity hint;
};

HudEntities create_hud(ecs::registry& reg, float screen_width, float screen_height);

// DebugOverlaySystem's text.
ecs::entity create_debug_text(ecs::registry& reg, float screen_width);

}
