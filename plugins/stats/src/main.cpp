#include "stats/TickStats.hpp"
#include "ecs/BaseSystem.hpp"
#include "game/PluginInterface.hpp"
#include <memory>

namespace {

class TickCounterSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<stats::TickStats>> {
public:
    void execute(float, Accessor sys, ecs::Command&) override
    {
        if (auto counts = sys.resource<stats::TickStats>(); counts.is_valid())
            ++counts->ticks;
    }
};

class FrameCounterSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<stats::TickStats>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

    void execute(float, Accessor sys, ecs::Command&) override
    {
        if (auto counts = sys.resource<stats::TickStats>(); counts.is_valid())
            ++counts->frames;
    }
};

struct StatsPlugin : PluginInterface {
    void on_init(ecs::registry& reg) override
    {
        reg.emplace_resource<stats::TickStats>();
        reg.systems().add_system(std::make_unique<TickCounterSystem>());
        reg.systems().add_system(std::make_unique<FrameCounterSystem>());
    }
};

}

std::string stats::describe(TickStats const& stats)
{
    return std::to_string(stats.ticks) + " ticks, " + std::to_string(stats.frames) + " frames";
}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<StatsPlugin>();
}
