#include "ecs/EngineState.hpp"
#include "editor/EditorSystem.hpp"
#include "game/PluginInterface.hpp"
#include <memory>

namespace {

struct EditorPlugin : PluginInterface {
    void on_init(ecs::registry& reg) override
    {
        // Nothing to draw on.
        if (auto state = reg.resource<ecs::EngineState>(); state.is_valid() && state->headless)
            return;
        reg.systems().add_system(std::make_unique<editor::EditorSystem>(reg));
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<EditorPlugin>();
}
