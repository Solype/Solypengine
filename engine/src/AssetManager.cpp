#include "AssetManager.hpp"

void AssetManager::clear()
{
    assets.clear();
}

std::shared_ptr<Asset> AssetManager::AssetHandler::get() const
{
    return manager->assets[id];
}


