#pragma once

#include "components/TickBehavior.hpp"
#include "ecs/BaseSystem.hpp"

// Calls every ecs::TickBehavior, one after the other. PreTick: no other
// system runs meanwhile, which is why they get the whole registry.
class TickBehaviorSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<ecs::TickBehavior>, ecs::RWComp<>>> {
public:
    explicit TickBehaviorSystem(ecs::registry& reg) : _reg(reg) {}
    void execute(float dt, Accessor sys_con, ecs::Command& command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::PreTick; }

private:
    ecs::registry& _reg;
};
