#pragma once

#include "World.hpp"

template <typename T, typename... Args>
T *World::spawn_actor(Args&&... args)
{
    static_assert(std::is_base_of<Actor, T>::value, "T must inherit from Actor");

    std::unique_ptr<T> actor = std::make_unique<T>(std::forward<Args>(args)...);
    actor->begin_to_play();
    T* pointer = actor.get();
    this->actors.push_back(std::move(actor));
    return pointer;
}
