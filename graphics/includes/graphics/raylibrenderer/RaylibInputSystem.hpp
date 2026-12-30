#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "graphics/UiOverlay.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include <array>
#include <unordered_set>

namespace renderer {

class RaylibInputSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<>>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
#ifdef SOLYPENGINE_EDITOR_TOOLS
        renderer::UiOverlay,
#endif
        renderer::WindowInfo
    >,
    ecs::Events<
        input::KeyEvent,
        input::CursorMovedEvent,
        input::MouseButtonEvent,
        input::MouseWheelEvent,
        input::GamepadButtonEvent,
        input::TextEvent
    >
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Input; }

private:
    std::unordered_set<int> _held_keys;
    // What the game was told is held: everything that is, except what was
    // pressed while a tool captured it (renderer::UiOverlay). Released for
    // the game as soon as the capture starts.
    std::unordered_set<int> _game_keys;
    bool _listens_to_fn = false;
    bool _fn_held = false; // for the game
    static constexpr int kMouseButtonCount = 7;
    std::array<bool, kMouseButtonCount> _game_buttons{};
    float _last_cursor_x = 0.f;
    float _last_cursor_y = 0.f;
    // Locking or freeing the cursor (RaylibRenderSystem, at the end of a
    // frame) moves it, and that jump shows up as mouse movement on the
    // next frame or the one after — which would snap a mouse-look view
    // sideways on every switch. dx/dy are dropped for this many frames
    // after the cursor mode changes.
    WindowInfo::CursorMode _cursor_mode = WindowInfo::CursorMode::Visible;
    int _frames_to_skip_motion = 0;
};

}
