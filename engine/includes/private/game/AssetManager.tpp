#pragma once

#include "AssetManager.hpp"
#include "assetsclass/Asset.hpp"

#include <raylib.h>

template<typename T, typename... Args>
AssetHandle<T> AssetManager::load(const std::string& key, Args&&... args)
{
    auto it = keyToId.find(key);

    if (it != keyToId.end()) {
        return make_handle<T>(it->second);
    }

    size_t id = nextId++;

    assets[id] = std::make_shared<T>(std::forward<Args>(args)...);
    keyToId[key] = id;

    return make_handle<T>(id);
}

template<typename T>
T* AssetManager::get(size_t id) const
{
    auto it = assets.find(id);
    if (it == assets.end())
        return nullptr;

    return dynamic_cast<T*>(it->second.get());
}


template<typename T>
AssetHandle<T> AssetManager::make_handle(size_t id)
{
    AssetHandle<T> h;
    h.manager = this;
    h.id = id;
    return h;
}

template<typename T>
T* AssetHandle<T>::get() const {
    return manager ? manager->get<T>(id) : nullptr;
}

template<typename T>
bool AssetHandle<T>::valid() const
{
    return manager != nullptr;
}
