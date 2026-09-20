#pragma once

#include "AssetStore.hpp"
#include "RenderId.hpp"
#include "ecs/Resource.hpp"
#include <string>

namespace assets {

// Holds an asset's path and resolves it into an AssetId at most once: the
// first get() call does the actual register_asset() (a string hash and a
// map lookup in AssetStore, even though the underlying load only happens
// the very first time any caller registers that path); every call after
// that just returns the id cached right here, no AssetStore lookup at
// all. Lets calling code refer to an asset by name without needing to
// pre-resolve it during setup or thread the resulting id through
// constructors itself.
template<typename T>
class LazyAsset {
public:
    explicit LazyAsset(std::string path);

    renderer::AssetId get(ecs::Resource<AssetStore> store);

private:
    const std::string _path;
    renderer::AssetId _id{0};
};

}

#include "templates/LazyAsset.tpp"
