#pragma once

#include "QueryIterator.hpp"
#include <tuple>
#include <cstddef>

namespace ecs {
    template <class... Containers>
    class Query {
        public:
            using iterator = Query_iterator<Containers...>;
            using iterator_tuple = typename iterator::iterator_tuple;
    
            Query(Containers&... cs);
    
            iterator begin();
            iterator end();
    
        private:
            static size_t _compute_size(Containers&... containers);
            static iterator_tuple _compute_end(Containers&... containers);
    
        private:
            iterator_tuple _begin;
            iterator_tuple _end;
            size_t _size;
    };
}


#include "Query.tpp"
