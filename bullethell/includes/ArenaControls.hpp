#pragma once

namespace bullethell {

// What the arena's terminal (TerminalSystem) switches.
// DiegeticSystem reads camera_pan, EnemySpawnSystem auto_spawn.
struct ArenaControls {
    bool night = false;
    bool camera_pan = true;
    // Robots dropping in on their own, every second or so: the terminal's
    // ROBOTS entry switches it on and off. Off at start.
    bool auto_spawn = false;
};

}
