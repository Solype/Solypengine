#pragma once

#include "ascii/Terminal.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Event.hpp"
#include "graphics/TextMetrics.hpp"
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
// A Windows console does report releases, and where each key is: there,
// keys are held until released, several at once, on any layout.
//
// Positions are given in WindowInfo pixels (one cell = width / cols of
// them). A terminal can't lock the cursor, and stops reporting it once it
// leaves the window. So while WindowInfo::cursor_mode is Locked, the
// pointer in the outer kEdgeZone of the window keeps moving as if the
// mouse kept going that way (faster closer to the edge, and on after it
// left through that side), and the held arrow keys move like the mouse.
class AsciiInputSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<>>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
        renderer::WindowInfo,
        renderer::TextMetrics,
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
    // The edge zones, as a share of the window, and their motion at the
    // very edge.
    static constexpr float kEdgeZone = 0.08f;
    static constexpr float kEdgePixelsPerSecond = 900.0f;
    // A pointer moving more than this share of the window in one report
    // jumped (it left the terminal and came back elsewhere).
    static constexpr float kMaxMotionShare = 0.25f;

    Terminal& _terminal;
    std::unordered_map<input::KeyCode, Held> _held;
    bool _azerty = false;
    float _cursor_x = 0.0f;
    float _cursor_y = 0.0f;
    bool _cursor_known = false;
#ifdef _WIN32
    // The console's mouse buttons down at its last report.
    unsigned long _console_buttons = 0;
#endif
};

}
