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
// `smooth`: the faces that meet at less than that many degrees are lit as one
// round surface, worked out once, as it is read. 0: as in the file.
class ModelAsset {
public:
    ModelAsset() = default;
    explicit ModelAsset(std::string path, float smooth = 0.0f);

    const std::string& get_path() const;
    float get_smooth() const { return _smooth; }

private:
    std::string _path;
    float _smooth = 0.0f;
};

// A texture the renderer draws into every frame, instead of one loaded
// from a file: what a components3d::Camera with this `target` sees, and the
// 2D elements carrying a components2d::CanvasTarget for it. Its id goes
// anywhere a texture id does — a Sprite, a Billboard, a Material's
// texture — so it ends up on an in-world screen, a mirror, a minimap.
//
// `name` tells targets apart: registering the same (name, width, height)
// again returns the same id, like any asset. Sizes in pixels. Backends
// without render targets (the ASCII one) ignore it.
class RenderTargetAsset {
public:
    RenderTargetAsset() = default;
    RenderTargetAsset(std::string name, int width, int height);

    const std::string& get_name() const;
    int get_width() const;
    int get_height() const;

private:
    std::string _name;
    int _width = 0;
    int _height = 0;
};

using AssetVariant = std::variant<
    TextureAsset,
    FontAsset,
    SoundAsset,
    MusicAsset,
    ShaderAsset,
    ModelAsset,
    RenderTargetAsset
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
