#pragma once

#include "ecs/ISystem.hpp"
#include "ecs/SystemContext.hpp"
#include "graphics/IRenderer.hpp"
#include <memory>

class RenderSystem: public ecs::ISystem
{
    public:
        void run(float dt, ecs::SystemContext);

    private:
        std::shared_ptr<renderer::IRenderer> _renderer;
};
