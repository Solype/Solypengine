#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace bullethell {

// What the arena's terminal (TerminalSystem) switches.
// DiegeticSystem reads camera_pan, EnemySpawnSystem auto_spawn.
struct ArenaControls {
    bool night = false;
    bool camera_pan = true;
    // Robots dropping in on their own, every second or so: the terminal's
    // ROBOTS entry switches it on and off. Off at start.
    bool auto_spawn = false;
    // The dungeon DungeonSystem builds (Dungeon.hpp); 0: none.
    std::uint32_t dungeon_seed = 0;
};

// Resource: what NightLightSystem turned down, to turn it up again. Not its
// own member: replaced during the night (the editor's build), it would take
// the night's intensities for the day's.
struct DayLight {
    bool night = false;
    // By entity, while it's night.
    std::unordered_map<std::size_t, float> intensity;
};

}
