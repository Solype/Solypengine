#pragma once

namespace ecs {

enum class SystemCategory {
    Startup,  // run once, sequentially, before the main loop
    Input,    // run every frame, sequentially, before Game — on the thread that
              // calls registry::run_systems (backends like raylib poll input
              // only from the thread that owns their window/context)
    Game,     // run every frame, parallelized across the thread pool
    Graphics, // run every frame, sequentially, after Game, on the thread that
              // calls registry::run_systems (rendering backends such as
              // raylib are bound to a single thread)
    Shutdown, // run once, sequentially, after the main loop has stopped
};

const char* to_string(SystemCategory category);

}
