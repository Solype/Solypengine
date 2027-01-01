#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ecs {

class registry;

// A plugin or the game to load, unload or reload, see
// EngineState::library_requests.
struct LibraryRequest {
    enum class Action {
        LoadPlugin,   // Core::load_plugin(plugin)
        UnloadPlugin, // Core::unload_plugin(plugin, keep_game ? Keep : Unload)
        ReloadPlugin, // Core::reload_plugin(plugin, keep_game ? Keep : Unload)
        UnloadGame,   // Core::unload_game()
        ReloadGame,   // Core::reload_game(): loads it again if it was unloaded
    };

    Action action = Action::ReloadPlugin;
    // Bare name ("physics"), for the *Plugin actions.
    std::string plugin;
    // Unload/ReloadPlugin: leave the game running instead of unloading it
    // (then reloading it) along with a plugin it lists.
    bool keep_game = false;
};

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

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // --- The editor's: left out of Release builds ---
    // A tool's own pause (the editor's), on top of the game's: every dt is
    // 0 whatever time_scale says, which the game keeps writing as it
    // likes. Games leave both alone.
    bool frozen = false;
    // Ticks to let through while frozen, at the game's own time_scale: one
    // by one, to watch a simulation step. Core counts it down.
    int frozen_steps = 0;

    // A tool wants the level played now (the editor's Play): a game goes
    // straight into it, past its menus. Set by the tool, put back to false
    // by the game once done; one without menus can ignore it.
    bool start_level = false;

    // The scenes open are being edited, not played: a game adds nothing to
    // them (its menus, its HUD). Set by the tool.
    bool editing = false;
#endif

    // The time scale that applies now, `frozen` included (frozen_steps
    // aside: that's for the next ticks only).
    float effective_time_scale() const
    {
#ifdef SOLYPENGINE_EDITOR_TOOLS
        if (frozen)
            return 0.0f;
#endif
        return time_scale;
    }

    // This frame's real elapsed time in seconds, before time_scale.
    // Written by Core before any system runs. Per frame, not per tick: a
    // Game system sees the same value on every tick of a frame.
    float unscaled_delta_time = 0.0f;

    // Length of one simulation tick, in seconds. Core runs the Game
    // category at this fixed rate, as many times per frame as real time
    // calls for (zero on a fast frame, several on a slow one), each tick
    // with dt = fixed_delta_time * time_scale. 0 = the old variable step:
    // exactly one tick per frame, with the frame's own dt.
    float fixed_delta_time = 1.0f / 60.0f;

    // Frames drawn per second, at most: Core sleeps off what is left of
    // each one. 0 = no limit. Doesn't change the tick rate, and headless
    // ignores it (it runs at the tick rate already).
    float max_fps = 120.0f;

    // Ticks run since startup. Core increments it before each tick, so
    // during a tick it is that tick's number (the first one is 1).
    std::uint64_t tick = 0;

    // How far real time has gone into the next tick, in [0, 1) — for
    // rendering in between two simulated states. 0 with a variable step.
    float tick_alpha = 0.0f;

    // Running without a renderer (--headless): no window, no input, no
    // Graphics systems — a dedicated server. Set by Core before the game's
    // on_init, so a game can skip what only matters on screen.
    bool headless = false;

    // The command line, program name excluded, as given: plugins read their
    // own options from it (the network plugin's --server, --connect...).
    // Set by Core before any plugin's on_init.
    std::vector<std::string> arguments;

    // Plugins and game to (un/re)load: push requests from any system, Core
    // carries them out in order at the end of the frame, after Graphics
    // (never while their systems run), then empties the list. A game can
    // ask for its own unload or reload this way.
    std::vector<LibraryRequest> library_requests;

    // For what needs the registry with no system running, deleting or
    // creating many entities at once: push a function from any system, Core
    // calls each once at the end of the frame, after Graphics and before
    // library_requests. What one of them adds waits for the next frame.
    std::vector<std::function<void(registry&)>> between_frames;

    // Set by a game whose between_frames or library_requests may take long
    // (building a level): they then run on another thread, nothing else of
    // the engine running meanwhile, and the window shows that it is loading
    // instead of not responding. They mustn't touch the renderer.
    bool loading_screen = false;
};

}
