#include "ecs/TypeId.hpp"
#include <mutex>
#include <unordered_map>

std::size_t ecs::detail::type_id_of(std::type_index type)
{
    // Only reached once per type (and per plugin copy of type_id<T>), so
    // a plain locked map is plenty.
    static std::mutex mutex;
    static std::unordered_map<std::type_index, std::size_t> ids;

    std::lock_guard<std::mutex> lock(mutex);
    auto const [it, inserted] = ids.try_emplace(type, ids.size());
    return it->second;
}
