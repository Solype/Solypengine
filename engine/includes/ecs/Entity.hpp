#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace ecs {

// An index (what component arrays are indexed by) plus the generation of
// that index when the handle was made. delete_entity bumps the index's
// generation, so a handle kept past its entity's deletion stops being
// valid (registry::is_entity_valid) even once the index is reused.
// Build one from a bare index with registry::entity_from_index, which
// gives the index's current generation.
class entity {
    public:

        entity(std::size_t index, std::uint32_t generation)
            : _index(static_cast<std::uint32_t>(index)), _generation(generation) {}
        ~entity() = default;

        inline operator std::size_t() const { return _index; }

        inline std::uint32_t generation() const { return _generation; }

        inline bool operator==(entity const &other) const
        {
            return _index == other._index && _generation == other._generation;
        }
        inline bool operator!=(entity const &other) const { return !(*this == other); }


    private:
        std::uint32_t _index;
        std::uint32_t _generation;
};

// Index `index` at its current generation in `generations` (a registry's,
// indices past its end: 0). registry::entity_from_index and queries use it.
inline entity entity_at(std::vector<std::uint32_t> const &generations, std::size_t index)
{
    return entity(index, index < generations.size() ? generations[index] : 0);
}

}

namespace std {
    template<> struct hash<ecs::entity> {
        size_t operator()(const ecs::entity& e) const {
            return hash<std::uint64_t>{}((std::uint64_t(e.generation()) << 32) | std::size_t(e));
        }
    };
}
