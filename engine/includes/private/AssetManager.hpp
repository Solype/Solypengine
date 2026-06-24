#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assetsclass/Asset.hpp"

template<typename T>
class AssetHandle;


class AssetManager
{
public:
    void clear();

    template<typename T, typename... Args>
    AssetHandle<T> load(const std::string& key, Args&&... args);

    template<typename T>
    T* get(size_t id) const;

private:
    template<typename T>
    AssetHandle<T> make_handle(size_t id);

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

    T* get() const;

    bool valid() const;

private:
    friend class AssetManager;
    AssetManager* manager = nullptr;
    size_t id = 0;
};

#include "AssetManager.tpp"
