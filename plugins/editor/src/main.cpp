#include "ecs/EngineState.hpp"
#include "editor/EditorSystem.hpp"
#include "game/PluginInterface.hpp"
#include "graphics/WindowInfo.hpp"
#include "scenes/Scenes.hpp"
#include <algorithm>
#include <memory>

namespace {

struct EditorPlugin : PluginInterface {
    EditorPlugin() { dependencies = { "scenes" }; }

    void on_init(ecs::registry& reg) override
    {
        auto state = reg.resource<ecs::EngineState>();
        // Nothing to draw on.
        if (state.is_valid() && state->headless)
            return;
        // --editor (always, built with `./build.sh editor`): the editor is
        // what opens, the game is played from it.
        bool const standalone = state.is_valid()
            && std::ranges::find(state->arguments, "--editor") != state->arguments.end();
        // Before the window opens, and before the game lays out its HUD.
        if (auto window = reg.resource<renderer::WindowInfo>(); standalone && window.is_valid()) {
            window->width = 1600;
            window->height = 900;
            window->title = "Solypengine Editor";
        }
        // The game comes after: straight to its level.
        if (auto scenes = reg.resource<scenes::Scenes>(); standalone && scenes.is_valid())
            scenes->edit("");
        if (standalone)
            state->editing = true;
        reg.systems().add_system(std::make_unique<editor::EditorSystem>(reg, standalone));
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<EditorPlugin>();
}
