#include "graphics/raylibrenderer/RaylibInputSystem.hpp"
#include "ecs/Command.hpp"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <raylib.h>
#include <array>
#include <utility>

namespace renderer {

namespace {

input::KeyCode map_key(int raylib_key)
{
    switch (raylib_key) {
        case KEY_A: return input::KeyCode::A;
        case KEY_B: return input::KeyCode::B;
        case KEY_C: return input::KeyCode::C;
        case KEY_D: return input::KeyCode::D;
        case KEY_E: return input::KeyCode::E;
        case KEY_F: return input::KeyCode::F;
        case KEY_G: return input::KeyCode::G;
        case KEY_H: return input::KeyCode::H;
        case KEY_I: return input::KeyCode::I;
        case KEY_J: return input::KeyCode::J;
        case KEY_K: return input::KeyCode::K;
        case KEY_L: return input::KeyCode::L;
        case KEY_M: return input::KeyCode::M;
        case KEY_N: return input::KeyCode::N;
        case KEY_O: return input::KeyCode::O;
        case KEY_P: return input::KeyCode::P;
        case KEY_Q: return input::KeyCode::Q;
        case KEY_R: return input::KeyCode::R;
        case KEY_S: return input::KeyCode::S;
        case KEY_T: return input::KeyCode::T;
        case KEY_U: return input::KeyCode::U;
        case KEY_V: return input::KeyCode::V;
        case KEY_W: return input::KeyCode::W;
        case KEY_X: return input::KeyCode::X;
        case KEY_Y: return input::KeyCode::Y;
        case KEY_Z: return input::KeyCode::Z;

        case KEY_ZERO:  return input::KeyCode::Num0;
        case KEY_ONE:   return input::KeyCode::Num1;
        case KEY_TWO:   return input::KeyCode::Num2;
        case KEY_THREE: return input::KeyCode::Num3;
        case KEY_FOUR:  return input::KeyCode::Num4;
        case KEY_FIVE:  return input::KeyCode::Num5;
        case KEY_SIX:   return input::KeyCode::Num6;
        case KEY_SEVEN: return input::KeyCode::Num7;
        case KEY_EIGHT: return input::KeyCode::Num8;
        case KEY_NINE:  return input::KeyCode::Num9;

        case KEY_UP:    return input::KeyCode::Up;
        case KEY_DOWN:  return input::KeyCode::Down;
        case KEY_LEFT:  return input::KeyCode::Left;
        case KEY_RIGHT: return input::KeyCode::Right;

        case KEY_SPACE:         return input::KeyCode::Space;
        case KEY_ENTER:         return input::KeyCode::Enter;
        case KEY_ESCAPE:        return input::KeyCode::Escape;
        case KEY_TAB:           return input::KeyCode::Tab;
        case KEY_LEFT_SHIFT:    return input::KeyCode::LeftShift;
        case KEY_RIGHT_SHIFT:   return input::KeyCode::RightShift;
        case KEY_LEFT_CONTROL:  return input::KeyCode::LeftControl;
        case KEY_RIGHT_CONTROL: return input::KeyCode::RightControl;
        case KEY_LEFT_ALT:      return input::KeyCode::LeftAlt;
        case KEY_RIGHT_ALT:     return input::KeyCode::RightAlt;
        case KEY_BACKSPACE:     return input::KeyCode::Backspace;
        case KEY_DELETE:        return input::KeyCode::Delete;
        case KEY_INSERT:        return input::KeyCode::Insert;
        case KEY_CAPS_LOCK:     return input::KeyCode::CapsLock;
        case KEY_HOME:          return input::KeyCode::Home;
        case KEY_END:           return input::KeyCode::End;
        case KEY_PAGE_UP:       return input::KeyCode::PageUp;
        case KEY_PAGE_DOWN:     return input::KeyCode::PageDown;

        case KEY_F1:  return input::KeyCode::F1;
        case KEY_F2:  return input::KeyCode::F2;
        case KEY_F3:  return input::KeyCode::F3;
        case KEY_F4:  return input::KeyCode::F4;
        case KEY_F5:  return input::KeyCode::F5;
        case KEY_F6:  return input::KeyCode::F6;
        case KEY_F7:  return input::KeyCode::F7;
        case KEY_F8:  return input::KeyCode::F8;
        case KEY_F9:  return input::KeyCode::F9;
        case KEY_F10: return input::KeyCode::F10;
        case KEY_F11: return input::KeyCode::F11;
        case KEY_F12: return input::KeyCode::F12;

        case KEY_KP_0: return input::KeyCode::Kp0;
        case KEY_KP_1: return input::KeyCode::Kp1;
        case KEY_KP_2: return input::KeyCode::Kp2;
        case KEY_KP_3: return input::KeyCode::Kp3;
        case KEY_KP_4: return input::KeyCode::Kp4;
        case KEY_KP_5: return input::KeyCode::Kp5;
        case KEY_KP_6: return input::KeyCode::Kp6;
        case KEY_KP_7: return input::KeyCode::Kp7;
        case KEY_KP_8: return input::KeyCode::Kp8;
        case KEY_KP_9: return input::KeyCode::Kp9;
        case KEY_KP_DECIMAL:  return input::KeyCode::KpDecimal;
        case KEY_KP_DIVIDE:   return input::KeyCode::KpDivide;
        case KEY_KP_MULTIPLY: return input::KeyCode::KpMultiply;
        case KEY_KP_SUBTRACT: return input::KeyCode::KpSubtract;
        case KEY_KP_ADD:      return input::KeyCode::KpAdd;
        case KEY_KP_ENTER:    return input::KeyCode::KpEnter;

        case KEY_MINUS:         return input::KeyCode::Minus;
        case KEY_EQUAL:         return input::KeyCode::Equal;
        case KEY_LEFT_BRACKET:  return input::KeyCode::LeftBracket;
        case KEY_RIGHT_BRACKET: return input::KeyCode::RightBracket;
        case KEY_BACKSLASH:     return input::KeyCode::Backslash;
        case KEY_SEMICOLON:     return input::KeyCode::Semicolon;
        case KEY_APOSTROPHE:    return input::KeyCode::Apostrophe;
        case KEY_COMMA:         return input::KeyCode::Comma;
        case KEY_PERIOD:        return input::KeyCode::Period;
        case KEY_SLASH:         return input::KeyCode::Slash;
        case KEY_GRAVE:         return input::KeyCode::Grave;
        case KEY_PAUSE:         return input::KeyCode::Pause;

        default: return input::KeyCode::Unknown;
    }
}

// Fn, for GLFW a key without a name, which raylib drops. A callback, so set
// from the thread of the window, as everything here.
constexpr int kFnScancode = 151; // X11's for KEY_WAKEUP, what ThinkPads send
GLFWkeyfun g_raylib_keys = nullptr;
bool g_fn_down = false;
bool g_fn_pressed = false; // since it was last read, even if already up

void on_key(GLFWwindow *window, int key, int scancode, int action, int mods)
{
#ifdef __linux__
    if (key == GLFW_KEY_UNKNOWN && scancode == kFnScancode) {
        g_fn_down = action != GLFW_RELEASE;
        g_fn_pressed = g_fn_pressed || action == GLFW_PRESS;
    }
#endif
    if (g_raylib_keys)
        g_raylib_keys(window, key, scancode, action, mods);
}

// In the order of input::GamepadButton.
constexpr std::array kGamepadButtons{
    GAMEPAD_BUTTON_RIGHT_FACE_DOWN, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, GAMEPAD_BUTTON_RIGHT_FACE_LEFT, GAMEPAD_BUTTON_RIGHT_FACE_UP,
    GAMEPAD_BUTTON_LEFT_FACE_UP, GAMEPAD_BUTTON_LEFT_FACE_DOWN, GAMEPAD_BUTTON_LEFT_FACE_LEFT, GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
    GAMEPAD_BUTTON_LEFT_TRIGGER_1, GAMEPAD_BUTTON_RIGHT_TRIGGER_1, GAMEPAD_BUTTON_LEFT_TRIGGER_2, GAMEPAD_BUTTON_RIGHT_TRIGGER_2,
    GAMEPAD_BUTTON_MIDDLE_LEFT, GAMEPAD_BUTTON_MIDDLE_RIGHT, GAMEPAD_BUTTON_MIDDLE, GAMEPAD_BUTTON_LEFT_THUMB, GAMEPAD_BUTTON_RIGHT_THUMB,
};

input::MouseButton map_mouse_button(int raylib_button)
{
    switch (raylib_button) {
        case MOUSE_BUTTON_LEFT:    return input::MouseButton::Left;
        case MOUSE_BUTTON_RIGHT:   return input::MouseButton::Right;
        case MOUSE_BUTTON_MIDDLE:  return input::MouseButton::Middle;
        case MOUSE_BUTTON_SIDE:    return input::MouseButton::Side;
        case MOUSE_BUTTON_EXTRA:   return input::MouseButton::Extra;
        case MOUSE_BUTTON_FORWARD: return input::MouseButton::Forward;
        case MOUSE_BUTTON_BACK:    return input::MouseButton::Back;
        default:                   return input::MouseButton::Left;
    }
}

}

void RaylibInputSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto key_events = sys_con.event<input::KeyEvent>();
    auto button_input = sys_con.resource<input::ButtonInput<input::KeyCode>>();

    // A tool's share of the input (the editor): all of it, and the game
    // gets none of what the tool captures.
#ifdef SOLYPENGINE_EDITOR_TOOLS
    UiOverlay::Input tool_input;
    bool keyboard_captured = false;
    bool mouse_captured = false;
    auto overlay = sys_con.resource<UiOverlay>();
    if (overlay.is_valid()) {
        keyboard_captured = overlay->capture_keyboard;
        mouse_captured = overlay->capture_mouse;
    }
#else
    constexpr bool keyboard_captured = false;
    constexpr bool mouse_captured = false;
#endif

    // No clear() here: just_pressed/just_released last until a tick has
    // seen them, and Core clears them then (see ButtonInput). key_events
    // is reset by the registry at the end of the frame.
    auto send_key = [&](input::KeyCode code, bool pressed) {
        if (key_events.is_valid())
            key_events->send({code, pressed});
        if (button_input.is_valid()) {
            if (pressed)
                button_input->press(code);
            else
                button_input->release(code);
        }
    };

    int raylib_key;
    while ((raylib_key = GetKeyPressed()) != 0) {
        input::KeyCode code = map_key(raylib_key);
        _held_keys.insert(raylib_key);
#ifdef SOLYPENGINE_EDITOR_TOOLS
        tool_input.keys.push_back({code, true});
#endif

        if (!keyboard_captured) {
            _game_keys.insert(raylib_key);
            send_key(code, true);
        }
    }

    if (GLFWwindow *const window = glfwGetCurrentContext(); window && !_listens_to_fn) {
        g_raylib_keys = glfwSetKeyCallback(window, on_key);
        _listens_to_fn = true;
    }
    // Its release may go to another window.
    g_fn_down = g_fn_down && IsWindowFocused();
    bool const fn_pressed = std::exchange(g_fn_pressed, false);
    if (bool const down = !keyboard_captured && (g_fn_down || fn_pressed); down != _fn_held) {
        _fn_held = down;
        send_key(input::KeyCode::Fn, down);
    }

    auto text_events = sys_con.event<input::TextEvent>();
    int codepoint;
    while ((codepoint = GetCharPressed()) != 0) {
#ifdef SOLYPENGINE_EDITOR_TOOLS
        tool_input.text.push_back(static_cast<char32_t>(codepoint));
#endif
        if (text_events.is_valid() && !keyboard_captured)
            text_events->send({ static_cast<char32_t>(codepoint) });
    }

    for (auto it = _held_keys.begin(); it != _held_keys.end(); ) {
        if (IsKeyUp(*it)) {
#ifdef SOLYPENGINE_EDITOR_TOOLS
            tool_input.keys.push_back({map_key(*it), false});
#endif
            it = _held_keys.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = _game_keys.begin(); it != _game_keys.end(); ) {
        if (keyboard_captured || IsKeyUp(*it)) {
            send_key(map_key(*it), false);
            it = _game_keys.erase(it);
        } else {
            ++it;
        }
    }

    // Before anyone lays anything out for this frame. Minimized, it has none.
    if (auto window = sys_con.resource<WindowInfo>(); window.is_valid() && GetScreenWidth() > 0 && GetScreenHeight() > 0) {
        window->width = GetScreenWidth();
        window->height = GetScreenHeight();
    }

    if (auto window = sys_con.resource<WindowInfo>(); window.is_valid() && window->effective_cursor_mode() != _cursor_mode) {
        _cursor_mode = window->effective_cursor_mode();
        _frames_to_skip_motion = 2;
    }
    bool const skip_motion = _frames_to_skip_motion > 0;
    if (skip_motion)
        --_frames_to_skip_motion;

    Vector2 const position = GetMousePosition();
#ifdef SOLYPENGINE_EDITOR_TOOLS
    tool_input.cursor = { position.x, position.y };
    tool_input.wheel = GetMouseWheelMove();
#endif
    Vector2 const delta = skip_motion ? Vector2{ 0.0f, 0.0f } : GetMouseDelta();
#ifdef SOLYPENGINE_EDITOR_TOOLS
    tool_input.cursor_delta = { delta.x, delta.y };
#endif

    auto cursor = sys_con.event<input::CursorMovedEvent>();
    if (cursor.is_valid() && !mouse_captured) {
        if (position.x != _last_cursor_x || position.y != _last_cursor_y || delta.x != 0.0f || delta.y != 0.0f) {
            cursor->send({position.x, position.y, delta.x, delta.y});
            _last_cursor_x = position.x;
            _last_cursor_y = position.y;
        }
    }

    auto mouse_events = sys_con.event<input::MouseButtonEvent>();
    auto mouse_buttons = sys_con.resource<input::ButtonInput<input::MouseButton>>();
    auto send_button = [&](input::MouseButton button, bool pressed) {
        if (mouse_events.is_valid())
            mouse_events->send({button, pressed});
        if (mouse_buttons.is_valid()) {
            if (pressed)
                mouse_buttons->press(button);
            else
                mouse_buttons->release(button);
        }
    };

    // No GetMouseButtonPressed()-style queue in raylib (unlike keys) — only
    // 7 buttons total, so polling each one's edge state every frame is
    // cheap enough.
    static_assert(MOUSE_BUTTON_BACK == kMouseButtonCount - 1);
    for (int b = MOUSE_BUTTON_LEFT; b <= MOUSE_BUTTON_BACK; ++b) {
        input::MouseButton button = map_mouse_button(b);

        if (IsMouseButtonPressed(b)) {
#ifdef SOLYPENGINE_EDITOR_TOOLS
            tool_input.buttons.push_back({button, true});
#endif
            if (!mouse_captured) {
                _game_buttons[b] = true;
                send_button(button, true);
            }
        }
#ifdef SOLYPENGINE_EDITOR_TOOLS
        if (IsMouseButtonReleased(b))
            tool_input.buttons.push_back({button, false});
#endif
        if (_game_buttons[b] && (mouse_captured || !IsMouseButtonDown(b))) {
            _game_buttons[b] = false;
            send_button(button, false);
        }
    }

    if (auto wheel = sys_con.event<input::MouseWheelEvent>(); wheel.is_valid() && !mouse_captured)
        if (Vector2 const turned = GetMouseWheelMoveV(); turned.x != 0.0f || turned.y != 0.0f)
            wheel->send({ turned.x, turned.y });

    if (auto gamepad = sys_con.event<input::GamepadButtonEvent>(); gamepad.is_valid() && !keyboard_captured)
        for (int pad = 0; pad < 4; ++pad) {
            if (!IsGamepadAvailable(pad))
                continue;
            for (std::size_t i = 0; i < kGamepadButtons.size(); ++i) {
                if (IsGamepadButtonPressed(pad, kGamepadButtons[i]))
                    gamepad->send({ static_cast<input::GamepadButton>(i), true });
                else if (IsGamepadButtonReleased(pad, kGamepadButtons[i]))
                    gamepad->send({ static_cast<input::GamepadButton>(i), false });
            }
        }

#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (overlay.is_valid()) {
        overlay->supported = true;
        overlay->display_size = { static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
        overlay->input = std::move(tool_input);
    }
#endif
}

}
