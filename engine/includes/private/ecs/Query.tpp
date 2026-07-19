#pragma once

#include "QueryIterator.hpp"
#include "Query.hpp"
#include <iostream>
#include <algorithm>
#include <utility>

template <class... Containers>
ecs::Query<Containers...>::Query(Containers&... cs)
    : _begin(std::make_tuple(std::begin(cs)...)),
      _end(_compute_end(cs...)),
      _size(_compute_size(cs...)) {}

template <class... Containers>
typename ecs::Query<Containers...>::iterator ecs::Query<Containers...>::begin()
{
    return iterator(_begin, _size);
}

template <class... Containers>
typename ecs::Query<Containers...>::iterator ecs::Query<Containers...>::end()
{
    auto it = iterator(_end, _size);
    it._idx = _size;
    return it;
}

template <class... Containers>
size_t ecs::Query<Containers...>::_compute_size(Containers&... containers)
{
    return std::min({std::size(containers)...});
}

template <class... Containers>
typename ecs::Query<Containers...>::iterator_tuple ecs::Query<Containers...>::_compute_end(Containers&... containers)
{
    auto ends = std::make_tuple(std::end(containers)...);
    return ends;
}
