#pragma once

namespace ecs {

template<typename T>
class Resource {

    public:
        Resource(T*);
        T* get();
        const T* get() const;
        bool is_valid() const;

    private:
        T *_resource;
};

}

#include "templates/Resource.tpp"
