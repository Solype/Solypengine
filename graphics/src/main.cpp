#include "graphics/RendererEntryPoint.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"

extern "C"
std::unique_ptr<renderer::IRenderer> starter()
{
    return std::make_unique<renderer::RaylibRenderer>();
}
