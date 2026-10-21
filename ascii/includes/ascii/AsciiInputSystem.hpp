#pragma once

#include "ascii/Terminal.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Event.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include <chrono>
#include <unordered_map>

namespace renderer {

// Reads the terminal's keys and mouse into the same resources and events
// as the raylib input system.
//
// A terminal only ever sends key *presses* (then the keyboard's
// auto-repeat while one is held), never releases. A key counts as held
// from its first press until the repeats stop: kFirstRepeatWait after the
// press (the keyboard's delay before repeating), then kRepeatWait after
// each repeat. So a tap holds a key for about half a second, and holding
// two keys at once doesn't work: the terminal only repeats the last one.
// shortcut: the kitty keyboard protocol reports real releases, in the
// terminals that support it; switch to it if this gets in the way.
//
// Positions are given in WindowInfo pixels (one cell = width / cols of
// them). A terminal can't lock the cursor: while WindowInfo::cursor_mode
// is Locked, the held arrow keys turn as mouse motion would.
class AsciiInputSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
        renderer::WindowInfo,
        ecs::EngineState
    >,
    ecs::Events<
        input::KeyEvent,
        input::CursorMovedEvent,
        input::MouseButtonEvent
    >
> {
public:
    explicit AsciiInputSystem(Terminal& terminal);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Input; }

private:
    using Clock = std::chrono::steady_clock;

    struct Held {
        Clock::time_point pressed_at;
        Clock::time_point release_at;
    };

    static constexpr std::chrono::milliseconds kFirstRepeatWait{ 550 };
    static constexpr std::chrono::milliseconds kRepeatWait{ 90 };
    // A second press of a key this soon after the first one is a new tap,
    // not the auto-repeat (which waits longer than this to start).
    static constexpr std::chrono::milliseconds kRetapWindow{ 250 };
    // Arrow keys standing in for the mouse while the cursor is Locked.
    static constexpr float kArrowPixelsPerSecond = 500.0f;

    Terminal& _terminal;
    std::unordered_map<input::KeyCode, Held> _held;
    bool _azerty = false;
    float _cursor_x = 0.0f;
    float _cursor_y = 0.0f;
};

}
