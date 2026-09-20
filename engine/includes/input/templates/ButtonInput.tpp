#pragma once
#include "../ButtonInput.hpp"

template<typename T>
void input::ButtonInput<T>::press(T button)
{
    if (_pressed.insert(button).second)
        _just_pressed.insert(button);
}

template<typename T>
void input::ButtonInput<T>::release(T button)
{
    if (_pressed.erase(button) > 0)
        _just_released.insert(button);
}

template<typename T>
void input::ButtonInput<T>::clear()
{
    _just_pressed.clear();
    _just_released.clear();
}

template<typename T>
bool input::ButtonInput<T>::pressed(T button) const
{
    return _pressed.contains(button);
}

template<typename T>
bool input::ButtonInput<T>::just_pressed(T button) const
{
    return _just_pressed.contains(button);
}

template<typename T>
bool input::ButtonInput<T>::just_released(T button) const
{
    return _just_released.contains(button);
}
