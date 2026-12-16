#pragma once

#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include <array>

// What TerminalSystem draws and is clicked on, created once by on_init.
namespace bullethell {

inline constexpr int kTerminalEntries = 4;

// The canvas, in pixels (16:10).
inline constexpr float kTerminalWidth = 320.0f;
inline constexpr float kTerminalHeight = 200.0f;
// Entry i: its text's top at kTerminalFirstEntry + i * kTerminalEntryStep;
// its row (what the mouse hits, what lights up) that step tall around it.
inline constexpr float kTerminalFirstEntry = 50.0f;
inline constexpr float kTerminalEntryStep = 32.0f;
inline constexpr float kTerminalTextSize = 20.0f;

constexpr float terminal_entry_middle(int entry)
{
    return kTerminalFirstEntry + static_cast<float>(entry) * kTerminalEntryStep + kTerminalTextSize * 0.5f;
}

struct TerminalEntities {
    ecs::entity panel;
    ecs::entity highlight;
    std::array<ecs::entity, kTerminalEntries> entries;
};

TerminalEntities create_terminal(ecs::registry& reg);

}
