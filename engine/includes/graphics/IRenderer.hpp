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
    virtual std::unique_ptr<ecs::ISystem> get_render_system() const = 0;

    // --- Loading assets ---
    virtual void load_assets(assets::AssetStore const &) = 0;
};

} // namespace renderer
