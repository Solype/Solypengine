#pragma once

namespace ecs {

enum class SystemCategory {
    Startup,  // run once, sequentially, before the main loop
    Input,    // run every frame, sequentially, before Game — on the thread that
              // calls registry::run_systems (backends like raylib poll input
              // only from the thread that owns their window/context)
    PreTick,  // run every simulation tick, sequentially, right before Game —
              // for what may touch anything (TickBehavior)
    Game,     // run every simulation tick (EngineState::fixed_delta_time:
              // zero, one or several times per frame), parallelized across
              // the thread pool
    Update,   // run every frame, sequentially, after the ticks and before
              // Graphics — per-frame logic that isn't simulation (camera,
              // HUD, debug readouts), on the thread that calls the registry
    Graphics, // run every frame, sequentially, after Game, on the thread that
              // calls registry::run_systems (rendering backends such as
              // raylib are bound to a single thread)
    Shutdown, // run once, sequentially, after the main loop has stopped
};

const char* to_string(SystemCategory category);

}
