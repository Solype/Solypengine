#pragma once

#include "AssetManager.hpp"
#include "assetsclass/Asset.hpp"

#include <raylib.h>

template<typename T>
std::shared_ptr<T> AssetManager::get(
    const std::string& path
) {
    auto it = assets.find(path);
    if (it != assets.end()) {
        return std::static_pointer_cast<T>(it->second);
    }
}


