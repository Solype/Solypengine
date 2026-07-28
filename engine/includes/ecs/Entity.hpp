#pragma once

#include <cstddef>

namespace ecs {

class entity {
    public:

        explicit entity(size_t const &s) : _id(s) {}
        ~entity() = default;

        inline operator size_t() const { return _id; }

        inline bool operator==(entity const &other) const { return _id == other._id; }
        inline bool operator!=(entity const &other) const { return _id != other._id; }


    private:
        size_t _id;
};


}