#pragma once

#include <array>
#include <span>

namespace bullethell {

// Where the game is. Only Playing runs the simulation (GameFlowSystem sets
// EngineState::time_scale to 0 in every other phase); gameplay systems
// also check it themselves, for the parts that don't depend on dt (input,
// spawning on an expired timer).
enum class Phase { Menu, Playing, Paused, GameOver };

enum class MenuAction { Play, Resume, Restart, MainMenu, Quit };

struct MenuEntry {
    char const *label;
    MenuAction action;
};

inline constexpr std::size_t kMaxMenuEntries = 3;

// The entries of each phase's menu, top to bottom — empty while Playing.
// Shared by GameFlowSystem (what Enter does) and HudSystem (what's drawn),
// so the two can't drift apart.
inline std::span<MenuEntry const> menu_entries(Phase phase)
{
    static constexpr std::array<MenuEntry, 2> kMenu{{
        { "Jouer", MenuAction::Play },
        { "Quitter", MenuAction::Quit },
    }};
    static constexpr std::array<MenuEntry, 3> kPaused{{
        { "Reprendre", MenuAction::Resume },
        { "Recommencer", MenuAction::Restart },
        { "Menu principal", MenuAction::MainMenu },
    }};
    static constexpr std::array<MenuEntry, 3> kGameOver{{
        { "Rejouer", MenuAction::Restart },
        { "Menu principal", MenuAction::MainMenu },
        { "Quitter", MenuAction::Quit },
    }};

    switch (phase) {
        case Phase::Menu: return kMenu;
        case Phase::Paused: return kPaused;
        case Phase::GameOver: return kGameOver;
        case Phase::Playing: break;
    }
    return {};
}

// Resource. `selected` indexes menu_entries(phase).
struct GameFlow {
    Phase phase = Phase::Menu;
    int selected = 0;
    // Online (--server / --connect): the world goes on whatever this
    // machine's menu shows, others are playing in it.
    bool online = false;

    // Whether the world simulates this frame: while Playing, or always
    // online.
    bool world_running() const { return phase == Phase::Playing || online; }
};

}
