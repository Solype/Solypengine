#pragma once

#include "Common.hpp"

template <typename T, typename... Args>
std::unique_ptr<T> create_actor(Args&&... args)
{
    static_assert(std::is_base_of<Actor, T>::value,
                  "T must inherit from Actor");

    std::unique_ptr<T> actor =
        std::make_unique<T>(std::forward<Args>(args)...);

    actor->begin_to_play();

    return actor;
}

template <typename T, typename... Args>
T* create_component(Actor* owner, Args&&... args)
{
    static_assert(std::is_base_of<Component, T>::value, "T must inherit from Component");

    if (!owner)
        return nullptr;

    std::unique_ptr<T> component = std::make_unique<T>(std::forward<Args>(args)...);

    T* rawPtr = component.get();

    owner->add_component(std::move(component));

    rawPtr->begin_to_play();

    return rawPtr;
}
