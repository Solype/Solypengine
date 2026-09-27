#pragma once

#include "RenderId.hpp"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace assets {

class TextureAsset {
public:
    TextureAsset() = default;
    explicit TextureAsset(std::string path);

    const std::string& get_path() const;

private:
    std::string _path;
};

class FontAsset {
public:
    FontAsset() = default;
    explicit FontAsset(std::string path);

    const std::string& get_path() const;

private:
    std::string _path;
};

class SoundAsset {
public:
    SoundAsset() = default;
    explicit SoundAsset(std::string path);

    const std::string& get_path() const;

private:
    std::string _path;
};

class MusicAsset {
public:
    MusicAsset() = default;
    explicit MusicAsset(std::string path);

    const std::string& get_path() const;

private:
    std::string _path;
};

class ShaderAsset {
public:
    ShaderAsset() = default;
    ShaderAsset(std::string vertexPath, std::string fragmentPath);

    const std::string& get_vertex_path() const;
    const std::string& get_fragment_path() const;

private:
    std::string _vertexPath;
    std::string _fragmentPath;
};

// A 3D model file (glTF/GLB, OBJ, IQM, M3D, VOX — whatever the backend's
// loader supports), static or skinned. Any animations the file carries
// are loaded along with it; see components3d::MeshRenderer and
// components3d::SkeletalAnimation.
class ModelAsset {
public:
    ModelAsset() = default;
    explicit ModelAsset(std::string path);

    const std::string& get_path() const;

private:
    std::string _path;
};

using AssetVariant = std::variant<
    TextureAsset,
    FontAsset,
    SoundAsset,
    MusicAsset,
    ShaderAsset,
    ModelAsset
>;

class AssetStore {
public:
    AssetStore() = default;

    template <typename T, typename ...Args>
    renderer::AssetId register_asset(Args&&... args);

    template <typename T>
    const T* get(renderer::AssetId id) const;

    const std::unordered_map<renderer::AssetId, AssetVariant>& get_all() const;

    void unregister_asset(renderer::AssetId id);
    bool contains(renderer::AssetId id) const;
    std::size_t size() const;
    void clear();

    // Atomically returns and clears the assets registered since the last
    // call — one Resource<AssetStore>::operator-> call, so a backend gets
    // a consistent snapshot instead of racing register_asset() calls from
    // other Game systems between separately-locked pending()+clear_pending()
    // steps. Comes back as (id, data) pairs, not just ids, so the caller
    // doesn't need a second locked call into get_all() to resolve them.
    std::vector<std::pair<renderer::AssetId, AssetVariant>> take_pending();

private:
    std::unordered_map<renderer::AssetId, AssetVariant> _assets;
    std::unordered_map<std::string, renderer::AssetId> _keyToId;
    std::vector<renderer::AssetId> _pending;
    std::size_t _nextId = 1; // 0 is kept for "invalid"
};


}

#include "templates/AssetStore.tpp"
