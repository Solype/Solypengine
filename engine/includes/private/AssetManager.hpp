#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assetsclass/Asset.hpp"

class AssetManager
{
public:
    void clear()
    {
        assets.clear();
    }

    template<typename T, typename... Args>
    AssetHandle<T> load(const std::string& key, Args&&... args)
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
    T* get(size_t id) const
    {
        auto it = assets.find(id);
        if (it == assets.end())
            return nullptr;

        return dynamic_cast<T*>(it->second.get());
    }

private:
    template<typename T>
    AssetHandle<T> make_handle(size_t id)
    {
        AssetHandle<T> h;
        h.manager = this;
        h.id = id;
        return h;
    }

private:
    size_t nextId = 1;

    std::unordered_map<size_t, std::shared_ptr<Asset>> assets;
    std::unordered_map<std::string, size_t> keyToId;
};






template<typename T>
class AssetHandle
{
public:
    AssetHandle() = default;

    T* get() const {
        return manager ? manager->get<T>(id) : nullptr;
    }

    bool valid() const {
        return manager != nullptr;
    }

private:
    friend class AssetManager;
    AssetManager* manager = nullptr;
    size_t id = 0;
};

#include "AssetManager.tpp"
