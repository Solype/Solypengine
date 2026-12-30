#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"

#include <tuple>
#include <type_traits>
#include <utility>

namespace ecs
{

namespace detail {

// `T const` is kept in the same array as T, only read.
template<typename Component>
using array_of = std::conditional_t<std::is_const_v<Component>,
    sparse_array<std::remove_const_t<Component>> const, sparse_array<Component>>;

}

// The entities that have all of Components; `T const` for one only read.
template<class... Components>
class Query
{
public:

    class iterator
    {
    public:

        using value_type = std::tuple<entity, Components&...>;
        using difference_type = std::ptrdiff_t;
        using iterator_category = std::forward_iterator_tag;

        iterator(std::tuple<detail::array_of<Components>&...> containers, std::vector<std::uint32_t> const& generations,
            std::size_t index);

        iterator& operator++();
        iterator operator++(int);

        value_type operator*() const;

        bool operator==(const iterator& other) const;
        bool operator!=(const iterator& other) const;

    private:

        void skip_invalid();

        template<std::size_t... Is>
        bool has_all(entity e, std::index_sequence<Is...>) const;

        template<std::size_t... Is>
        value_type make_value(entity e, std::index_sequence<Is...>) const;

    private:

        std::tuple<detail::array_of<Components>&...> _containers;
        std::vector<std::uint32_t> const* _generations;
        std::size_t _index;
    };

public:

    // generations: the registry's (registry::generations), so the entities
    // handed out carry their current generation.
    Query(std::vector<std::uint32_t> const& generations, detail::array_of<Components>&... containers);

    iterator begin();
    iterator end();

    // Where the part-th of `parts` equal shares of the list starts: the
    // share goes up to split(part + 1, parts), and split(parts, parts) is
    // end(). Equal in entities that have the first of Components, some of
    // which may not have the others: put the rarest first.
    iterator split(std::size_t part, std::size_t parts);
    // How many have the first of Components: never less than what the query gives.
    std::size_t size_hint() const;

private:

    std::tuple<detail::array_of<Components>&...> _containers;
    std::vector<std::uint32_t> const& _generations;
};

}

#include "templates/Query.tpp"
