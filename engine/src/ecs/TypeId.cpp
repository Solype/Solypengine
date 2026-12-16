#include "ecs/TypeId.hpp"
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

std::size_t ecs::detail::type_id_of(std::type_index type)
{
    // Only reached once per type (and per plugin copy of type_id<T>), so
    // a plain locked map is plenty.
    static std::mutex mutex;
    // By name, not by std::type_index: that one points into the library the
    // type came from, which may be unloaded by the next call.
    static std::unordered_map<std::string, std::size_t> ids;

    std::lock_guard<std::mutex> lock(mutex);
    std::string key = type.name();
    // In an anonymous namespace: two files can each have their own type of
    // that name, told apart by where it is.
    if (key.find("_GLOBAL__N_") != std::string::npos)
        key += "@" + std::to_string(reinterpret_cast<std::uintptr_t>(type.name()));
    auto const [it, inserted] = ids.try_emplace(std::move(key), ids.size());
    return it->second;
}
