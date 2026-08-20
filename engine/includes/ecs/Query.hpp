#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"

#include <tuple>
#include <utility>

namespace ecs
{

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

        iterator(std::tuple<sparse_array<Components>&...> containers, std::size_t index);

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

        std::tuple<sparse_array<Components>&...> _containers;
        std::size_t _index;
    };

public:

    Query(sparse_array<Components>&... containers);

    iterator begin();
    iterator end();

private:

    std::tuple<sparse_array<Components>&...> _containers;
};

}

#include "templates/Query.tpp"
