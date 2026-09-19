#pragma once
#include "../Resource.hpp"

template<typename T>
ecs::Resource<T>::LockedAccess::LockedAccess(T* ptr, std::recursive_mutex& mutex)
    : _ptr(ptr), _lock(mutex)
{
}

template<typename T>
T* ecs::Resource<T>::LockedAccess::operator->() const
{
    return _ptr;
}

template<typename T>
ecs::Resource<T>::Resource(T* ptr, std::recursive_mutex* mutex)
    : _ptr(ptr), _mutex(mutex)
{
}

template<typename T>
typename ecs::Resource<T>::LockedAccess ecs::Resource<T>::operator->() const
{
    return LockedAccess(_ptr, *_mutex);
}

template<typename T>
bool ecs::Resource<T>::is_valid() const
{
    return _ptr != nullptr;
}
