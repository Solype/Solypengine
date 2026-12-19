#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bullethell {

// Where the game is. Only Playing runs the simulation solo
// (GameFlowSystem sets EngineState::time_scale to 0 in every other
// phase); gameplay systems also check it themselves, for the parts that
// don't depend on dt (input, spawning on an expired timer). Join is the
// screen where the server's address is typed.
enum class Phase { Menu, Playing, Paused, GameOver, Join };

// The scenes (bullethell/scenes/, one file each) with a part in the code:
// the menu's backdrop, and the level to begin with, the only one online.
inline constexpr char const *kMenuScene = "main_menu";
inline constexpr char const *kFirstLevel = "arena";

// The screens are scenes too, added over those: texts and buttons, whose
// actions GameFlowSystem carries out. They're told apart by their names.
inline constexpr std::string_view kScreenPrefix = "ui_";
inline bool is_screen(std::string_view scene) { return scene.starts_with(kScreenPrefix); }

// Any other scene is a level the main menu offers.
inline bool is_level(std::string_view scene) { return !is_screen(scene) && scene != kMenuScene; }

// Resource.
struct GameFlow {
    Phase phase = Phase::Menu;
    // The level "Jouer" opens.
    std::string level = kFirstLevel;
    // The phase that starts once the scene asked for is open, between two
    // frames: never over the one before.
    std::optional<Phase> next_phase;
    // Online (--server / --connect, or from the menu): the world goes on
    // whatever this machine's menu shows, others are playing in it.
    bool online = false;
    // The debug overlay (F3).
    bool debug = false;
    // Those GameFlowSystem has added.
    std::vector<std::string> screens;

    // Whether the world simulates this frame: while Playing, or always
    // online.
    bool world_running() const { return phase == Phase::Playing || online; }
};

}
