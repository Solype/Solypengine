#pragma once
#include "../Event.hpp"
#include <iterator>

template<typename T>
void ecs::Event<T>::send(T event)
{
    _events.push_back(std::move(event));
}

template<typename T>
std::vector<T> const& ecs::Event<T>::read() const
{
    return _events;
}

template<typename T>
void ecs::Event<T>::clear()
{
    _events.clear();
}

template<typename T>
bool ecs::Event<T>::empty() const
{
    return _events.empty();
}

template<typename T>
void ecs::Event<T>::replace(std::vector<T> new_events)
{
    _events = std::move(new_events);
}

template<typename T>
void ecs::Event<T>::append(std::vector<T> more_events)
{
    _events.insert(_events.end(), std::make_move_iterator(more_events.begin()), std::make_move_iterator(more_events.end()));
}
