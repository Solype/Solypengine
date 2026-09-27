#pragma once
#include "../AssetStore.hpp"
#include <sstream>
#include <typeinfo>
#include <utility>

// In the header (not AssetStore.cpp) so any argument types work — string
// literals, temporaries, lvalues. Explicitly instantiating a fixed list
// in the .cpp only ever matched `const std::string&` exactly: anything
// else compiled fine and then failed when a game's .so was loaded.

template <typename T, typename... Args>
renderer::AssetId assets::AssetStore::register_asset(Args&&... args)
{
    // The same asset registered twice (same type, same arguments) gets the
    // same id back instead of being loaded again.
    std::ostringstream oss;
    oss << typeid(T).name();
    ((oss << "|" << args), ...);

    std::string key = oss.str();

    auto it = _keyToId.find(key);
    if (it != _keyToId.end())
        return it->second;

    renderer::AssetId id(_nextId++);
    _assets.emplace(id, T(std::forward<Args>(args)...));
    _keyToId.emplace(std::move(key), id);
    _pending.push_back(id);
    return id;
}

template <typename T>
const T* assets::AssetStore::get(renderer::AssetId id) const
{
    auto it = _assets.find(id);
    if (it == _assets.end())
        return nullptr;

    return std::get_if<T>(&it->second);
}
