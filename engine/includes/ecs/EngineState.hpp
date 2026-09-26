#pragma once

namespace ecs {

// Base resource carrying engine-lifecycle state any system may need to
// read or set — e.g. the render system sets should_stop once the window
// backend reports it should close, and Core's main loop reads it to know
// when to stop.
struct EngineState {
    // Set to true (never back to false) to end the main loop after the
    // current frame — from the window's close button, or a game's own
    // "Quit" menu entry.
    bool should_stop = false;

    // Multiplies the dt every system receives each frame: 0 freezes the
    // whole simulation (movement, gravity, timers — anything driven by
    // dt) for pause/menu screens, 1 is real time, in between is slow
    // motion. Systems that must keep running on real time regardless
    // (UI animation, FPS counters) read unscaled_delta_time instead.
    float time_scale = 1.0f;

    // This frame's real elapsed time in seconds, before time_scale.
    // Written by Core before any system runs.
    float unscaled_delta_time = 0.0f;
};

}
