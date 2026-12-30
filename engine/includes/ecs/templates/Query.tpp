#pragma once

#include "../Query.hpp"

namespace ecs
{

template<class... Components>
Query<Components...>::Query(
    std::vector<std::uint32_t> const& generations, detail::array_of<Components>&... containers)
    :
    _containers(containers...),
    _generations(generations)
{
}

template<class... Components>
typename Query<Components...>::iterator
Query<Components...>::begin()
{
    return iterator(_containers, _generations, 0);
}

template<class... Components>
typename Query<Components...>::iterator
Query<Components...>::end()
{
    return iterator(_containers, _generations, std::get<0>(_containers).used_indices().size());
}

template<class... Components>
typename Query<Components...>::iterator
Query<Components...>::split(std::size_t part, std::size_t parts)
{
    return iterator(_containers, _generations, size_hint() * part / parts);
}

template<class... Components>
std::size_t Query<Components...>::size_hint() const
{
    return std::get<0>(_containers).used_indices().size();
}

// ============================================================================
// Iterator
// ============================================================================

template<class... Components>
Query<Components...>::iterator::iterator(std::tuple<detail::array_of<Components>&...> containers,
    std::vector<std::uint32_t> const& generations, std::size_t index) :
    _containers(containers),
    _generations(&generations),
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
    entity const e = entity_at(*_generations, std::get<0>(_containers).used_indices()[_index]);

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
        entity const e = entity_at(*_generations, used[_index]);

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
