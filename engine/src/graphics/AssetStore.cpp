#include "graphics/AssetStore.hpp"
#include "graphics/RenderId.hpp"
#include <utility>

namespace assets {

// ----- TextureAsset -----

TextureAsset::TextureAsset(std::string path)
    : _path(std::move(path))
{
}

const std::string& TextureAsset::get_path() const
{
    return _path;
}

// ----- FontAsset -----

FontAsset::FontAsset(std::string path)
    : _path(std::move(path))
{
}

const std::string& FontAsset::get_path() const
{
    return _path;
}

// ----- SoundAsset -----

SoundAsset::SoundAsset(std::string path)
    : _path(std::move(path))
{
}

const std::string& SoundAsset::get_path() const
{
    return _path;
}

// ----- MusicAsset -----

MusicAsset::MusicAsset(std::string path)
    : _path(std::move(path))
{
}

const std::string& MusicAsset::get_path() const
{
    return _path;
}

// ----- ShaderAsset -----

ShaderAsset::ShaderAsset(std::string vertexPath, std::string fragmentPath)
    : _vertexPath(std::move(vertexPath)), _fragmentPath(std::move(fragmentPath))
{
}

const std::string& ShaderAsset::get_vertex_path() const
{
    return _vertexPath;
}

const std::string& ShaderAsset::get_fragment_path() const
{
    return _fragmentPath;
}

// ----- ModelAsset -----

ModelAsset::ModelAsset(std::string path, float smooth)
    : _path(std::move(path)), _smooth(smooth)
{
}

const std::string& ModelAsset::get_path() const
{
    return _path;
}

// ----- RenderTargetAsset -----

RenderTargetAsset::RenderTargetAsset(std::string name, int width, int height)
    : _name(std::move(name)), _width(width), _height(height)
{
}

const std::string& RenderTargetAsset::get_name() const
{
    return _name;
}

int RenderTargetAsset::get_width() const
{
    return _width;
}

int RenderTargetAsset::get_height() const
{
    return _height;
}

void AssetStore::unregister_asset(renderer::AssetId id)
{
    auto it = _assets.find(id);
    if (it == _assets.end())
        return;

    for (auto pathIt = _keyToId.begin(); pathIt != _keyToId.end(); ++pathIt) {
        if (pathIt->second == id) {
            _keyToId.erase(pathIt);
            break;
        }
    }
    _assets.erase(it);
}

bool AssetStore::contains(renderer::AssetId id) const
{
    return _assets.find(id) != _assets.end();
}

std::size_t AssetStore::size() const
{
    return _assets.size();
}

void AssetStore::clear()
{
    _assets.clear();
    _keyToId.clear();
    _pending.clear();
    _nextId = 1;
}

const std::unordered_map<renderer::AssetId, AssetVariant>& AssetStore::get_all() const
{
    return _assets;
}

std::vector<std::pair<renderer::AssetId, AssetVariant>> AssetStore::take_pending()
{
    std::vector<std::pair<renderer::AssetId, AssetVariant>> result;
    result.reserve(_pending.size());

    for (renderer::AssetId const& id : _pending) {
        auto it = _assets.find(id);
        if (it != _assets.end())
            result.emplace_back(id, it->second);
    }

    _pending.clear();
    return result;
}

} // namespace assets
