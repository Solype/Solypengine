#pragma once

#include "ecs/ISystem.hpp"
#include <glm/glm.hpp>
#include <memory>

namespace renderer {

class IRenderer {
public:
    virtual ~IRenderer() = default;

    // --- Render cycling ---
    // Every step of the renderer's lifecycle is exposed as an ISystem, so
    // that the engine loop never talks to the renderer directly (rendering
    // backends such as raylib are bound to a single thread, and only the
    // system scheduler knows which thread is allowed to touch them).
    //
    // The init-window system reads renderer::WindowInfo (a base resource)
    // instead of taking dimensions/title directly, and the render system
    // writes ecs::EngineState::should_stop once the backend reports the
    // window should close (e.g. raylib's WindowShouldClose) instead of
    // taking a reference to flip — both must be emplaced as resources
    // before Startup systems run.
    virtual std::unique_ptr<ecs::ISystem> get_init_window_system() const = 0;
    virtual std::unique_ptr<ecs::ISystem> get_close_window_system() = 0;
    virtual std::unique_ptr<ecs::ISystem> get_render_system() const = 0;

    // --- Input ---
    // Polls the backend's input state once per frame (Input category, runs
    // before Game) and turns it into ecs::Event<input::KeyEvent> /
    // ecs::Event<input::CursorMovedEvent> — both must be emplaced as
    // resources before Startup systems run. Game code reads those queues
    // instead of calling the backend's input functions directly.
    virtual std::unique_ptr<ecs::ISystem> get_input_system() const = 0;

    // --- Audio ---
    // Plays a sound whenever an entity's audio::AudioSource::play_requested
    // is true (Graphics category — the audio device, like the window, is
    // bound to the thread that owns the backend's context).
    virtual std::unique_ptr<ecs::ISystem> get_audio_system() const = 0;

    // --- Assets ---
    // Drains AssetStore::pending() into the backend's own asset cache every
    // frame (Graphics category, registered after the init-window system so
    // the window/audio device already exist by the first frame it runs).
    // Assets can be registered on the AssetStore resource at any point —
    // from GameInterface::on_init for the initial load, or from any Game
    // system at runtime — and get picked up on the next Graphics phase.
    // Not const: it populates the backend's own asset cache.
    virtual std::unique_ptr<ecs::ISystem> get_load_assets_system() = 0;

    // --- Loading ---
    // A whole frame that only says it is loading, the window answering the
    // system meanwhile. By Core, on the thread of the window, over and over
    // while something long runs on another one (EngineState::loading_screen).
    virtual void draw_loading() const {}
};

} // namespace renderer
