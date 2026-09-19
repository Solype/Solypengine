#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include <unordered_set>

namespace renderer {

class RaylibInputSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<
        ecs::Event<input::KeyEvent>,
        ecs::Event<input::CursorMovedEvent>,
        ecs::Event<input::MouseButtonEvent>,
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>
    >
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Input; }

private:
    std::unordered_set<int> _held_keys;
    float _last_cursor_x = 0.f;
    float _last_cursor_y = 0.f;
};

}
