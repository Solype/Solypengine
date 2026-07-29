#pragma once

#include <cstddef>
#include <functional>
#include <glm/glm.hpp>
#include <string>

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

namespace std {
    template<> struct hash<ecs::entity> {
        size_t operator()(const ecs::entity& e) const {
            size_t id = e;
            return hash<size_t>{}(e);
        }
    };
}
