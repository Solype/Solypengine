#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>

namespace bullethell {

// Where the game is. Only Playing runs the simulation solo
// (GameFlowSystem sets EngineState::time_scale to 0 in every other
// phase); gameplay systems also check it themselves, for the parts that
// don't depend on dt (input, spawning on an expired timer). Join is the
// screen where the server's address is typed.
enum class Phase { Menu, Playing, Paused, GameOver, Join };

enum class MenuAction { Play, Level, Resume, Restart, MainMenu, Quit, Host, Join, Connect, Back, Leave };

struct MenuEntry {
    char const *label;
    MenuAction action;
};

inline constexpr std::size_t kMaxMenuEntries = 5;

// The entries of each phase's menu, top to bottom — empty while Playing.
// `online`: in a network session (pausing offers to leave it instead of
// a new run). Shared by GameFlowSystem (what Enter or a click does) and
// HudSystem (what's drawn), so the two can't drift apart.
inline std::span<MenuEntry const> menu_entries(Phase phase, bool online)
{
    static constexpr std::array<MenuEntry, 5> kMenu{{
        { "Jouer", MenuAction::Play },
        // HudSystem adds its name.
        { "Niveau : ", MenuAction::Level },
        { "Héberger une partie", MenuAction::Host },
        { "Rejoindre une partie", MenuAction::Join },
        { "Quitter", MenuAction::Quit },
    }};
    static constexpr std::array<MenuEntry, 3> kPaused{{
        { "Reprendre", MenuAction::Resume },
        { "Recommencer", MenuAction::Restart },
        { "Menu principal", MenuAction::MainMenu },
    }};
    static constexpr std::array<MenuEntry, 3> kPausedOnline{{
        { "Reprendre", MenuAction::Resume },
        { "Quitter la partie", MenuAction::Leave },
        { "Quitter le jeu", MenuAction::Quit },
    }};
    static constexpr std::array<MenuEntry, 3> kGameOver{{
        { "Rejouer", MenuAction::Restart },
        { "Menu principal", MenuAction::MainMenu },
        { "Quitter", MenuAction::Quit },
    }};
    static constexpr std::array<MenuEntry, 2> kJoin{{
        { "Se connecter", MenuAction::Connect },
        { "Retour", MenuAction::Back },
    }};

    switch (phase) {
        case Phase::Menu: return online ? std::span<MenuEntry const>(kPausedOnline) : kMenu;
        case Phase::Paused: return online ? std::span<MenuEntry const>(kPausedOnline) : kPaused;
        case Phase::GameOver: return kGameOver;
        case Phase::Join: return kJoin;
        case Phase::Playing: break;
    }
    return {};
}

// Where menu entry `index` is drawn (HudSystem) and clicked
// (MenuPointerSystem): centered on the screen, its text's top at
// menu_entry_top, about kMenuEntryHeight tall.
inline constexpr float kMenuEntryHeight = 36.0f;
inline constexpr float kMenuEntrySpacing = 56.0f;
inline float menu_entry_top(std::size_t index, float screen_height)
{
    return screen_height * 0.5f + static_cast<float>(index) * kMenuEntrySpacing;
}

// The scenes (bullethell/scenes/, one file each) with a part in the code:
// the menu's backdrop, and the level to begin with, the only one online.
// Any other one is a level the main menu offers.
inline constexpr char const *kMenuScene = "main_menu";
inline constexpr char const *kFirstLevel = "arena";

// Resource. `selected` indexes menu_entries(phase, online).
struct GameFlow {
    Phase phase = Phase::Menu;
    int selected = 0;
    // An entry clicked with the mouse (MenuPointerSystem), carried out by
    // GameFlowSystem on its next tick as Enter would be; -1: none.
    int clicked = -1;
    // The level "Jouer" opens.
    std::string level = kFirstLevel;
    // The phase that starts once the scene asked for is open, between two
    // frames: never over the one before.
    std::optional<Phase> next_phase;
    // Online (--server / --connect, or from the menu): the world goes on
    // whatever this machine's menu shows, others are playing in it.
    bool online = false;
    // The Join screen's address field: "host" or "host:port".
    std::string address = "127.0.0.1";

    // Whether the world simulates this frame: while Playing, or always
    // online.
    bool world_running() const { return phase == Phase::Playing || online; }
};

}
