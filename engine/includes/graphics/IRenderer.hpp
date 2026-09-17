#pragma once

#include "ecs/ISystem.hpp"
#include "graphics/AssetStore.hpp"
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
    // should_stop is set to true by the render system once the backend
    // reports the window should close (e.g. raylib's WindowShouldClose).
    virtual std::unique_ptr<ecs::ISystem> get_init_window_system(int width, int height, const std::string& title) const = 0;
    virtual std::unique_ptr<ecs::ISystem> get_close_window_system() const = 0;
    virtual std::unique_ptr<ecs::ISystem> get_render_system(bool& should_stop) const = 0;

    // --- Loading assets ---
    virtual void load_assets(assets::AssetStore const &) = 0;
};

} // namespace renderer
