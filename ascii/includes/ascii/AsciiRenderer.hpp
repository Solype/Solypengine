#pragma once

#include "graphics/IRenderer.hpp"
#include "ascii/ModelLibrary.hpp"
#include "ascii/Terminal.hpp"
#include <memory>

namespace renderer {

// A renderer for the terminal: the 3D world rendered on the CPU at 2 x 4
// samples per character cell, lit like the raylib renderer (same lights,
// fog and specular), animated glTF models included, then printed as the
// ASCII character and colors closest to each cell's samples. The 2D
// components (HUD, menus) are laid over it in cells. No GPU, no window:
// it runs anywhere a 256-color terminal does.
//
// Not drawn: textures (Sprite), custom Material shaders, shadows and
// sound.
class AsciiRenderer : public IRenderer {
public:
    std::unique_ptr<ecs::ISystem> get_init_window_system() const override;
    std::unique_ptr<ecs::ISystem> get_close_window_system() override;
    std::unique_ptr<ecs::ISystem> get_render_system() const override;
    std::unique_ptr<ecs::ISystem> get_input_system() const override;
    std::unique_ptr<ecs::ISystem> get_audio_system() const override;
    std::unique_ptr<ecs::ISystem> get_load_assets_system() override;

private:
    // Behind pointers so the const getters above can still hand the
    // systems a mutable terminal.
    std::unique_ptr<Terminal> _terminal = std::make_unique<Terminal>();
    std::unique_ptr<ModelLibrary> _models = std::make_unique<ModelLibrary>();
};

}
