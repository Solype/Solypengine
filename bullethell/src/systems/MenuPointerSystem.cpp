#include "MenuPointerSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>
#include <string>

void MenuPointerSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid())
        return;
    bullethell::Phase const phase = flow->phase;

    bool moved = false;
    if (auto cursor = sys_con.event<input::CursorMovedEvent>(); cursor.is_valid()) {
        for (auto const& event : cursor->read()) {
            _cursor_x = event.x;
            _cursor_y = event.y;
            moved = true;
        }
    }
    bool clicking = false;
    if (auto buttons = sys_con.event<input::MouseButtonEvent>(); buttons.is_valid())
        for (auto const& event : buttons->read())
            if (event.pressed && event.button == input::MouseButton::Left)
                clicking = true;

    // Typing the address: printable ASCII only (a host name or an IP and
    // a port), and not too long to show.
    if (phase == bullethell::Phase::Join) {
        std::string address = flow->address;
        if (auto text = sys_con.event<input::TextEvent>(); text.is_valid())
            for (auto const& event : text->read())
                if (event.codepoint > 32 && event.codepoint < 127 && address.size() < 64)
                    address.push_back(static_cast<char>(event.codepoint));
        if (auto keys = sys_con.event<input::KeyEvent>(); keys.is_valid())
            for (auto const& event : keys->read())
                if (event.pressed && event.key == input::KeyCode::Backspace && !address.empty())
                    address.pop_back();
        flow->address = address;
    }

    if (phase == bullethell::Phase::Playing || _cursor_x < 0.0f)
        return;
    auto window = sys_con.resource<renderer::WindowInfo>();
    if (!window.is_valid())
        return;
    float const width = static_cast<float>(window->width);
    float const height = static_cast<float>(window->height);

    // Wide enough for the longest label, centered as HudSystem draws them.
    constexpr float kHalfWidth = 260.0f;
    constexpr float kMargin = 10.0f;
    std::size_t const count = bullethell::menu_entries(phase, flow->online).size();
    for (std::size_t i = 0; i < count; ++i) {
        float const top = bullethell::menu_entry_top(i, height);
        bool const over = std::abs(_cursor_x - width * 0.5f) <= kHalfWidth
            && _cursor_y >= top - kMargin && _cursor_y <= top + bullethell::kMenuEntryHeight + kMargin;
        if (!over)
            continue;
        // Only when the mouse moves: the keyboard keeps its selection
        // under a still cursor.
        if (moved)
            flow->selected = static_cast<int>(i);
        if (clicking)
            flow->clicked = static_cast<int>(i);
        break;
    }
}
