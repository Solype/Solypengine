#include "ascii/AsciiInputSystem.hpp"
#include "ecs/Command.hpp"
#include <curses.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace renderer {

namespace {

using input::KeyCode;

// Terminals send characters, not key positions, while the games bind
// physical keys (W/A/S/D is ZQSD on AZERTY, as with raylib). On AZERTY,
// the letters that sit elsewhere are mapped back to the QWERTY key at
// their position. shortcut: letters only; the digit row and punctuation
// still go by character.
//
// The layout: SOLYPENGINE_KEYBOARD (azerty or qwerty) if set, else the
// system's (XKB_DEFAULT_LAYOUT, or the XKBLAYOUT that localectl writes to
// /etc/vconsole.conf; the first of a list), else the locale. fr and be are
// AZERTY unless their variant is bepo or dvorak. shortcut: a layout only
// chosen in the desktop session (GNOME input sources) isn't seen; set
// SOLYPENGINE_KEYBOARD then.
bool azerty_keyboard()
{
    if (char const* layout = std::getenv("SOLYPENGINE_KEYBOARD"))
        return std::string_view(layout) == "azerty";

    std::string layout;
    std::string variant;
    if (char const* env = std::getenv("XKB_DEFAULT_LAYOUT")) {
        layout = env;
        char const* env_variant = std::getenv("XKB_DEFAULT_VARIANT");
        variant = env_variant ? env_variant : "";
    } else {
        std::ifstream conf("/etc/vconsole.conf");
        for (std::string line; std::getline(conf, line);) {
            if (line.starts_with("XKBLAYOUT="))
                layout = line.substr(10);
            else if (line.starts_with("XKBVARIANT="))
                variant = line.substr(11);
        }
    }
    auto first = [](std::string value) {
        std::erase(value, '"');
        return value.substr(0, value.find(','));
    };
    if (!layout.empty()) {
        std::string const name = first(layout);
        std::string const kind = first(variant);
        return (name == "fr" || name == "be") && !kind.starts_with("bepo") && !kind.starts_with("dvorak");
    }

    char const* lang = std::getenv("LANG");
    std::string_view const locale = lang ? lang : "";
    return locale.starts_with("fr_FR") || locale.starts_with("fr_BE");
}

KeyCode map_char(wint_t ch, bool azerty)
{
    if (ch >= L'A' && ch <= L'Z')
        ch = ch - L'A' + L'a';
    if (azerty) {
        switch (ch) {
            case L'a': return KeyCode::Q;
            case L'q': return KeyCode::A;
            case L'z': return KeyCode::W;
            case L'w': return KeyCode::Z;
            case L'm': return KeyCode::Semicolon;
            case L',': return KeyCode::M;
            default: break;
        }
    }
    if (ch >= L'a' && ch <= L'z')
        return static_cast<KeyCode>(static_cast<int>(KeyCode::A) + static_cast<int>(ch - L'a'));
    if (ch >= L'0' && ch <= L'9')
        return static_cast<KeyCode>(static_cast<int>(KeyCode::Num0) + static_cast<int>(ch - L'0'));

    switch (ch) {
        case L' ':  return KeyCode::Space;
        case L'\r':
        case L'\n': return KeyCode::Enter;
        case 27:    return KeyCode::Escape;
        case L'\t': return KeyCode::Tab;
        case 8:
        case 127:   return KeyCode::Backspace;
        case L'-':  return KeyCode::Minus;
        case L'=':  return KeyCode::Equal;
        case L'[':  return KeyCode::LeftBracket;
        case L']':  return KeyCode::RightBracket;
        case L'\\': return KeyCode::Backslash;
        case L';':  return KeyCode::Semicolon;
        case L'\'': return KeyCode::Apostrophe;
        case L',':  return KeyCode::Comma;
        case L'.':  return KeyCode::Period;
        case L'/':  return KeyCode::Slash;
        case L'`':  return KeyCode::Grave;
        default:    return KeyCode::Unknown;
    }
}

KeyCode map_function_key(wint_t key)
{
    if (key >= static_cast<wint_t>(KEY_F(1)) && key <= static_cast<wint_t>(KEY_F(12)))
        return static_cast<KeyCode>(static_cast<int>(KeyCode::F1) + static_cast<int>(key - KEY_F(1)));

    switch (key) {
        case KEY_UP:        return KeyCode::Up;
        case KEY_DOWN:      return KeyCode::Down;
        case KEY_LEFT:      return KeyCode::Left;
        case KEY_RIGHT:     return KeyCode::Right;
        case KEY_ENTER:     return KeyCode::Enter;
        case KEY_BACKSPACE: return KeyCode::Backspace;
        case KEY_DC:        return KeyCode::Delete;
        case KEY_IC:        return KeyCode::Insert;
        case KEY_HOME:      return KeyCode::Home;
        case KEY_END:       return KeyCode::End;
        case KEY_PPAGE:     return KeyCode::PageUp;
        case KEY_NPAGE:     return KeyCode::PageDown;
        default:            return KeyCode::Unknown;
    }
}

}

AsciiInputSystem::AsciiInputSystem(Terminal& terminal)
    : _terminal(terminal)
    , _azerty(azerty_keyboard())
{
}

void AsciiInputSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    float real_dt = 0.0f;
    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid()) {
        if (Terminal::interrupted())
            state->should_stop = true;
        real_dt = state->unscaled_delta_time;
    }
    if (!_terminal.is_open())
        return;

    auto key_events = sys_con.event<input::KeyEvent>();
    auto keys = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    auto mouse_events = sys_con.event<input::MouseButtonEvent>();
    auto mouse_buttons = sys_con.resource<input::ButtonInput<input::MouseButton>>();

    // No clear() of the ButtonInputs here either: Core clears them once a
    // tick has seen them (see ButtonInput).
    auto send_key = [&](KeyCode key, bool pressed) {
        if (key_events.is_valid())
            key_events->send({ key, pressed });
        if (keys.is_valid())
            pressed ? keys->press(key) : keys->release(key);
    };
    auto send_button = [&](input::MouseButton button, bool pressed) {
        if (mouse_events.is_valid())
            mouse_events->send({ button, pressed });
        if (mouse_buttons.is_valid())
            pressed ? mouse_buttons->press(button) : mouse_buttons->release(button);
    };

    float width = 1.0f;
    float height = 1.0f;
    bool locked = false;
    if (auto window = sys_con.resource<WindowInfo>(); window.is_valid()) {
        width = static_cast<float>(std::max(window->width, 1));
        height = static_cast<float>(std::max(window->height, 1));
        locked = window->cursor_mode == WindowInfo::CursorMode::Locked;
    }
    float const pixels_per_col = width / static_cast<float>(std::max(_terminal.cols(), 1));
    float const pixels_per_row = height / static_cast<float>(std::max(_terminal.rows(), 1));

    Clock::time_point const now = Clock::now();
    float dx = 0.0f;
    float dy = 0.0f;

    wint_t ch = 0;
    int kind = 0;
    while ((kind = get_wch(&ch)) != ERR) {
        if (kind == KEY_CODE_YES && ch == KEY_MOUSE) {
            MEVENT mouse;
            if (getmouse(&mouse) != OK)
                continue;
            float const x = (static_cast<float>(mouse.x) + 0.5f) * pixels_per_col;
            float const y = (static_cast<float>(mouse.y) + 0.5f) * pixels_per_row;
            // The first report, or the pointer coming back in somewhere
            // else after leaving the terminal: a jump, not a motion.
            bool const jump = !_cursor_known
                || std::abs(x - _cursor_x) > width * kMaxMotionShare || std::abs(y - _cursor_y) > height * kMaxMotionShare;
            if (!jump) {
                dx += x - _cursor_x;
                dy += y - _cursor_y;
            }
            _cursor_x = x;
            _cursor_y = y;
            _cursor_known = true;
            constexpr std::pair<mmask_t, mmask_t> kMasks[] = {
                { BUTTON1_PRESSED, BUTTON1_RELEASED },
                { BUTTON3_PRESSED, BUTTON3_RELEASED },
                { BUTTON2_PRESSED, BUTTON2_RELEASED },
            };
            constexpr input::MouseButton kButtons[] = {
                input::MouseButton::Left, input::MouseButton::Right, input::MouseButton::Middle
            };
            for (std::size_t i = 0; i < std::size(kMasks); ++i) {
                if (mouse.bstate & kMasks[i].first)
                    send_button(kButtons[i], true);
                if (mouse.bstate & kMasks[i].second)
                    send_button(kButtons[i], false);
            }
            continue;
        }

        KeyCode const key = kind == KEY_CODE_YES ? map_function_key(ch) : map_char(ch, _azerty);
        if (key == KeyCode::Unknown)
            continue;

        auto held = _held.find(key);
        if (held != _held.end() && now - held->second.pressed_at < kRetapWindow) {
            send_key(key, false);
            _held.erase(held);
            held = _held.end();
        }
        if (held == _held.end()) {
            send_key(key, true);
            _held[key] = { now, now + kFirstRepeatWait };
        } else {
            held->second.release_at = now + kRepeatWait;
        }
    }

    for (auto it = _held.begin(); it != _held.end();) {
        if (now >= it->second.release_at) {
            send_key(it->first, false);
            it = _held.erase(it);
        } else {
            ++it;
        }
    }

    if (locked) {
        auto axis = [&](KeyCode negative, KeyCode positive) {
            return static_cast<float>(_held.contains(positive)) - static_cast<float>(_held.contains(negative));
        };
        dx += axis(KeyCode::Left, KeyCode::Right) * kArrowPixelsPerSecond * real_dt;
        dy += axis(KeyCode::Up, KeyCode::Down) * kArrowPixelsPerSecond * real_dt;

        // Edge zones: -1 at the very edge, 0 at the zone's inner border.
        auto edge = [](float position, float size) {
            float const zone = size * kEdgeZone;
            if (position < zone)
                return position / zone - 1.0f;
            if (position > size - zone)
                return (position - (size - zone)) / zone;
            return 0.0f;
        };
        if (_cursor_known) {
            dx += edge(_cursor_x, width) * kEdgePixelsPerSecond * real_dt;
            dy += edge(_cursor_y, height) * kEdgePixelsPerSecond * real_dt;
        }
    }
    if (dx != 0.0f || dy != 0.0f) {
        if (auto cursor = sys_con.event<input::CursorMovedEvent>(); cursor.is_valid())
            cursor->send({ _cursor_x, _cursor_y, dx, dy });
    }
}

}
