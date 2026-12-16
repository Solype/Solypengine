#pragma once

#include "ecs/Command.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include <functional>

namespace ecs {

// Code of one entity's own, run every tick: what "Event Tick" is in Unreal.
// For behaviors that don't deserve a system; many entities doing the same
// are better off with one, which runs in parallel.
//
//   reg.emplace_component<ecs::TickBehavior>(door,
//       [open = 0.0f](ecs::registry& reg, ecs::entity self, float dt, ecs::Command&) mutable {
//           open += dt;
//           reg.get_components<ecs::Transform>()[self]->set_local_position({ 0.0f, 0.0f, open * 10.0f });
//       });
//
// Runs alone, before the tick's Game systems (SystemCategory::PreTick), so
// before the physics: it may read and write any component or resource.
// Creating or deleting entities, adding or removing components: through the
// Command, as in a system, done by the time the Game systems run. Not called
// while the game is paused (dt 0).
//
// Never saved in a scene nor replicated: code puts it, online on each
// machine that wants it. One made by a plugin must be gone before that
// plugin is unloaded: its code goes too (the game's entities do by
// themselves).
struct TickBehavior {
    std::function<void(registry& reg, entity self, float dt, Command& command)> on_tick;
};

}
