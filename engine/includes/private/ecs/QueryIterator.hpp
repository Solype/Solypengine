#pragma once

#include <tuple>
#include <iterator>
#include <optional>
#include <type_traits>
#include <utility>

namespace ecs {

    template <class... Containers>
    class Query;

    template <class... Containers>
    class Query_iterator {
        public:
            template <class Container>
            using iterator_t = decltype(std::begin(std::declval<Container&>()));

            template <class Container>
            using it_reference_t = typename std::iterator_traits<iterator_t<Container>>::reference;

            using value_type = std::tuple<size_t, it_reference_t<Containers>...>;
            using reference = value_type;
            using pointer = void;
            using difference_type = std::ptrdiff_t;
            using iterator_category = std::forward_iterator_tag;
            using iterator_tuple = std::tuple<iterator_t<Containers>...>;

            Query_iterator(iterator_tuple const& it_tuple, size_t max);
            Query_iterator(Query_iterator const& z) = default;

            Query_iterator& operator++();

            Query_iterator operator++(int);

            value_type operator*();

            friend bool operator==(Query_iterator const& lhs, Query_iterator const& rhs) {
                return lhs._idx == rhs._idx;
            }

            friend bool operator!=(Query_iterator const& lhs, Query_iterator const& rhs) {
                return !(lhs == rhs);
            }

            friend class Query<Containers...>;

        private:
            template <size_t... Is>

            void incr_all(std::index_sequence<Is...>);

            template <size_t... Is>
            value_type to_value(std::index_sequence<Is...>);

            iterator_tuple _current;
            size_t _max;
            size_t _idx;
            static constexpr auto _seq = std::index_sequence_for<Containers...>{};
    };
}

#include "QueryIterator.tpp"
