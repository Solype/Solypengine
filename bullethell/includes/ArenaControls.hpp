#pragma once

namespace bullethell {

// What the arena's terminal (TerminalSystem) switches and asks for.
// DiegeticSystem reads camera_pan, EnemySpawnSystem the spawning.
struct ArenaControls {
    bool night = false;
    bool camera_pan = true;
    // Robots dropping in on their own, every second or so. Off while the
    // diegetic UI is being tested: the terminal drops them one at a time.
    bool auto_spawn = false;
    // Robots asked for from the terminal, not dropped yet.
    int spawn_requests = 0;
};

}
