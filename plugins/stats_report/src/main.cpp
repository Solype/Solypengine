#include "stats/TickStats.hpp"
#include "ecs/BaseSystem.hpp"
#include "game/PluginInterface.hpp"
#include <cstdio>
#include <memory>

namespace {

class ReportSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<stats::TickStats>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Shutdown; }

    void execute(float, Accessor sys, ecs::Command&) override
    {
        auto counts = sys.resource<stats::TickStats>();
        if (!counts.is_valid())
            return;
        // stats::describe lives in libstats: calling it is what makes this
        // plugin link against stats. Reading TickStats, which the stats
        // plugin registers in its on_init, is what needs it initialized
        // first (`dependencies` below).
        stats::TickStats const snapshot{ counts->ticks, counts->frames };
        printf("[stats_report] %s\n", stats::describe(snapshot).c_str());
    }
};

struct StatsReportPlugin : PluginInterface {
    StatsReportPlugin() { dependencies = { "stats" }; }

    void on_init(ecs::registry& reg) override
    {
        reg.systems().add_system(std::make_unique<ReportSystem>());
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<StatsReportPlugin>();
}
