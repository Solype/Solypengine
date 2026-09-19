#pragma once

#include "RenderId.hpp"
#include <cstddef>
#include <string>
#include <unordered_map>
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

using AssetVariant = std::variant<
    TextureAsset,
    FontAsset,
    SoundAsset,
    MusicAsset,
    ShaderAsset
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

    // Assets registered since the last clear_pending() — lets a backend
    // load just what's new each frame (e.g. RaylibLoadAssetsSystem)
    // instead of rescanning/reloading the whole store, the same way
    // Command defers entity creation/deletion to be applied once, rather
    // than acting immediately from wherever register_asset() was called.
    const std::vector<renderer::AssetId>& pending() const;
    void clear_pending();

private:
    std::unordered_map<renderer::AssetId, AssetVariant> _assets;
    std::unordered_map<std::string, renderer::AssetId> _keyToId;
    std::vector<renderer::AssetId> _pending;
    std::size_t _nextId = 1; // 0 is kept for "invalid"
};


}
