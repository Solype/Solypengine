#pragma once

#include "RenderId.hpp"
#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>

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

    std::optional<renderer::AssetId> find(const std::string& path) const;
    void unregister_asset(renderer::AssetId id);
    bool contains(renderer::AssetId id) const;
    std::size_t size() const;
    void clear();

private:
    std::unordered_map<renderer::AssetId, AssetVariant> _assets;
    std::unordered_map<std::string, renderer::AssetId> _keyToId;
    std::size_t _nextId = 1; // 0 réservé pour "invalide"
};


}
