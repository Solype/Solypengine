#pragma once

#include "QueryIterator.hpp"
#include <iostream>

template <class... Containers>
ecs::Query_iterator<Containers...>::Query_iterator(iterator_tuple const& it_tuple, size_t max)
    : _current(it_tuple), _max(max), _idx(0)
{}

template <class... Containers>
ecs::Query_iterator<Containers...>& ecs::Query_iterator<Containers...>::operator++()
{
    incr_all(_seq);
    ++_idx;
    return *this;
}

template <class... Containers>
ecs::Query_iterator<Containers...> ecs::Query_iterator<Containers...>::operator++(int)
{
    Query_iterator temp = *this;
    ++(*this);
    return temp;
}

template <class... Containers>
typename ecs::Query_iterator<Containers...>::value_type ecs::Query_iterator<Containers...>::operator*()
{
    return to_value(_seq);
}

template <class... Containers>
template <size_t... Is>
void ecs::Query_iterator<Containers...>::incr_all(std::index_sequence<Is...>)
{
    ((++std::get<Is>(_current)), ...);
}

template <class... Containers>
template <size_t... Is>
typename ecs::Query_iterator<Containers...>::value_type
ecs::Query_iterator<Containers...>::to_value(std::index_sequence<Is...>) {
    return {this->_idx, (*std::get<Is>(_current))...};
}
