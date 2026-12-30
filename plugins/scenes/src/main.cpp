#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "game/PluginInterface.hpp"
#include "scenes/Scenes.hpp"
#include <memory>

namespace {

// Has the requests of the frame carried out at its end.
class ScenesSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<scenes::Scenes, ecs::EngineState>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

    void execute(float, Accessor sys, ecs::Command&) override
    {
        if (!sys.resource<scenes::Scenes>()->has_requests())
            return;
        sys.resource<ecs::EngineState>()->between_frames.push_back([](ecs::registry& reg) {
            if (auto scenes = reg.resource<scenes::Scenes>(); scenes.is_valid())
                scenes->apply(reg);
        });
    }
};

struct ScenesPlugin : PluginInterface {
    void on_init(ecs::registry& reg) override
    {
        reg.describe_component<scenes::Persistent>();
        reg.emplace_resource<scenes::Scenes>();
        reg.systems().add_system(std::make_unique<ScenesSystem>());
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<ScenesPlugin>();
}
