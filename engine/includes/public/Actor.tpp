#pragma once

#include "Actor.hpp"

template<typename T>
T* Actor::get_component() const
{
    for (const auto& component : components)
    {
        if (auto ptr = dynamic_cast<T*>(component.get()))
            return ptr;
    }

    return nullptr;
}
