#include "graphics/RendererEntryPoint.hpp"
#include "ascii/AsciiRenderer.hpp"

extern "C"
std::unique_ptr<renderer::IRenderer> starter()
{
    return std::make_unique<renderer::AsciiRenderer>();
}
