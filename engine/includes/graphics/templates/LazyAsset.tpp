#pragma once
#include "../LazyAsset.hpp"

template<typename T>
assets::LazyAsset<T>::LazyAsset(std::string path)
    : _path(std::move(path))
{
}

template<typename T>
renderer::AssetId assets::LazyAsset<T>::get(ecs::Resource<AssetStore> store)
{
    if (_id == renderer::AssetId{0} && store.is_valid())
        _id = store->register_asset<T>(_path);
    return _id;
}
