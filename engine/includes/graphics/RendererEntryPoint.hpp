#pragma once

#include "graphics/IRenderer.hpp"
#include <memory>

// Entry point every renderer backend library must export — mirrors the
// content library's GameInterface starter(). Declared here so Core can
// call it without knowing which concrete backend provides it.
//
// For now the backend (graphics/) is compiled as a static library and
// linked directly into the engine executable, so this call resolves at
// link time. The signature is exactly what
// DLLoader<renderer::IRenderer>::getSym("starter") expects once the
// backend becomes a real shared library loaded at runtime instead.
extern "C" std::unique_ptr<renderer::IRenderer> starter();
