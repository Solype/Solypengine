#pragma once
#include "../Resource.hpp"

template<typename T>
bool ecs::Resource<T>::is_valid() const
{
    return this->_resource != nullptr;
}

template<typename T>
ecs::Resource<T>::Resource(T*data):
    _resource(data)
{}

template<typename T>
T* ecs::Resource<T>::get()
{
    return this->_resource;
}

template<typename T>
const T* ecs::Resource<T>::get() const
{
    return this->_resource;
}
