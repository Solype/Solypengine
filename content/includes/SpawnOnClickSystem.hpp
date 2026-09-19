#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/InputEvents.hpp"
#include <random>

// Left-click spawns a randomly sized, randomly rotated rectangle at the
// cursor — demonstrates mouse button events, cursor-position events, and
// creating an entity on the fly from inside a Game system via Command
// (spawning directly through the registry wouldn't be safe here: other
// Game systems may be iterating concurrently).
class SpawnOnClickSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<renderer::WindowInfo>,
    ecs::Events<input::MouseButtonEvent, input::CursorMovedEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    float _cursor_x = 0.0f;
    float _cursor_y = 0.0f;
    // Only ever touched by this system's own execute() (never two
    // instances, never concurrently), so no synchronization needed.
    std::mt19937 _rng{std::random_device{}()};
};
