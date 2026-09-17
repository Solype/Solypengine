#pragma once

namespace ecs {

enum class SystemCategory {
    Startup,  // run once, sequentially, before the main loop
    Game,     // run every frame, parallelized across the thread pool
    Graphics, // run every frame, sequentially, on the thread that calls registry::run_systems
              // (rendering backends such as raylib are bound to a single thread)
    Shutdown, // run once, sequentially, after the main loop has stopped
};

}
