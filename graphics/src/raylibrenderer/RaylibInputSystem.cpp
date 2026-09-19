#include "graphics/raylibrenderer/RaylibInputSystem.hpp"
#include "ecs/Command.hpp"
#include <raylib.h>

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

        default: return input::KeyCode::Unknown;
    }
}

}

void RaylibInputSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto key_events = sys_con.resource<ecs::Event<input::KeyEvent>>();
    auto button_input = sys_con.resource<input::ButtonInput<input::KeyCode>>();

    if (key_events.is_valid())
        key_events.get()->clear();
    if (button_input.is_valid())
        button_input.get()->clear();

    int raylib_key;
    while ((raylib_key = GetKeyPressed()) != 0) {
        input::KeyCode code = map_key(raylib_key);
        _held_keys.insert(raylib_key);

        if (key_events.is_valid())
            key_events.get()->send({code, true});
        if (button_input.is_valid())
            button_input.get()->press(code);
    }

    for (auto it = _held_keys.begin(); it != _held_keys.end(); ) {
        if (IsKeyUp(*it)) {
            input::KeyCode code = map_key(*it);

            if (key_events.is_valid())
                key_events.get()->send({code, false});
            if (button_input.is_valid())
                button_input.get()->release(code);

            it = _held_keys.erase(it);
        } else {
            ++it;
        }
    }

    auto cursor = sys_con.resource<ecs::Event<input::CursorMovedEvent>>();
    if (cursor.is_valid()) {
        cursor.get()->clear();

        Vector2 pos = GetMousePosition();
        if (pos.x != _last_cursor_x || pos.y != _last_cursor_y) {
            cursor.get()->send({pos.x, pos.y});
            _last_cursor_x = pos.x;
            _last_cursor_y = pos.y;
        }
    }
}

}
