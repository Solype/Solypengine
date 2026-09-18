#pragma once

namespace ecs {

// Base resource carrying engine-lifecycle flags any system may need to read
// or set — e.g. the render system sets should_stop once the window backend
// reports it should close, and Core's main loop reads it to know when to
// stop. Extend with more flags here as the engine grows (paused, ...).
struct EngineState {
    bool should_stop = false;
};

}
