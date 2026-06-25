#pragma once

#include "Common.hpp"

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
