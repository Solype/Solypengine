#pragma once

#include <glm/glm.hpp>
#include "RenderId.hpp"

using Vec2 = glm::vec2;
// using Color = glm:

namespace renderer {

class IRenderer {
public:
    virtual ~IRenderer() = default;

    // --- Render cycling ---
    virtual void beginFrame() = 0;
    virtual void endFrame() = 0;
    virtual void render() = 0;


    virtual void load_assets();
};

class Renderer2D : public IRenderer {
public:
    ~Renderer2D() override = default;

    // --- Render cycling ---
    void beginFrame() override = 0;
    void endFrame() override = 0;
    void render() override = 0;
};

} // namespace renderer
