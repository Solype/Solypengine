#pragma once

#include "graphics/IRenderer.hpp"
#include <memory>

// Entry point every renderer backend library must export — mirrors a
// game library's GameInterface starter(). Core never links against it:
// it dlopen()s the backend from ./renderers and looks this symbol up via
// DLLoader<renderer::IRenderer>::getSym("starter").
extern "C" std::unique_ptr<renderer::IRenderer> starter();
