#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/components2d.hpp"

// Ticks Stats::survived_time forward (while alive) and keeps the score
// text in sync every frame.
class StatsDisplaySystem : public ecs::BaseSystem<
    ecs::Components<components2d::Text>,
    ecs::Resources<bullethell::Stats>
> {
public:
    explicit StatsDisplaySystem(ecs::entity stats_text);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _stats_text;
};
