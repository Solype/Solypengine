#pragma once

#include "../Query.hpp"

namespace ecs
{

template<class... Components>
Query<Components...>::Query(
    sparse_array<Components>&... containers)
    :
    _containers(containers...)
{
}

template<class... Components>
typename Query<Components...>::iterator
Query<Components...>::begin()
{
    return iterator(_containers, 0);
}

template<class... Components>
typename Query<Components...>::iterator
Query<Components...>::end()
{
    return iterator(_containers, std::get<0>(_containers).used_indices().size());
}

// ============================================================================
// Iterator
// ============================================================================

template<class... Components>
Query<Components...>::iterator::iterator(std::tuple<sparse_array<Components>&...> containers, std::size_t index) :
    _containers(containers),
    _index(index)
{
    skip_invalid();
}

template<class... Components>
typename Query<Components...>::iterator&
Query<Components...>::iterator::operator++()
{
    ++_index;
    skip_invalid();
    return *this;
}

template<class... Components>
typename Query<Components...>::iterator
Query<Components...>::iterator::operator++(int)
{
    iterator tmp = *this;
    ++(*this);
    return tmp;
}

template<class... Components>
typename Query<Components...>::iterator::value_type
Query<Components...>::iterator::operator*() const
{
    entity e(std::get<0>(_containers).used_indices()[_index]);

    return make_value(e, std::index_sequence_for<Components...>{});
}

template<class... Components>
bool Query<Components...>::iterator::operator==(
    const iterator& other) const
{
    return _index == other._index;
}

template<class... Components>
bool Query<Components...>::iterator::operator!=(
    const iterator& other) const
{
    return !(*this == other);
}

template<class... Components>
void Query<Components...>::iterator::skip_invalid()
{
    auto const& used = std::get<0>(_containers).used_indices();

    while (_index < used.size())
    {
        entity e(used[_index]);

        if (has_all(e, std::index_sequence_for<Components...>{}))
            return;

        ++_index;
    }
}

template<class... Components>
template<std::size_t... Is>
bool Query<Components...>::iterator::has_all(entity e, std::index_sequence<Is...>) const
{
    return (std::get<Is>(_containers).contains(e) && ...);
}

template<class... Components>
template<std::size_t... Is>
typename Query<Components...>::iterator::value_type
Query<Components...>::iterator::make_value(entity e, std::index_sequence<Is...>) const
{
    return {e, std::get<Is>(_containers)[e].value()...};
}

}
