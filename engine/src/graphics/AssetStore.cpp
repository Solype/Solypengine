#include "graphics/AssetStore.hpp"
#include "graphics/RenderId.hpp"
#include <utility>
#include <sstream>
#include <typeinfo>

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

ModelAsset::ModelAsset(std::string path)
    : _path(std::move(path))
{
}

const std::string& ModelAsset::get_path() const
{
    return _path;
}

template <typename T, typename... Args>
renderer::AssetId AssetStore::register_asset(Args&&... args)
{
    // Create a unique key based on the type and all args
    std::ostringstream oss;
    oss << typeid(T).name();
    ((oss << "|" << args), ...); // fold expression C++17

    std::string key = oss.str();

    auto it = _keyToId.find(key);
    if (it != _keyToId.end())
        return it->second;

    renderer::AssetId id(_nextId++);
    _assets.emplace(id, T(std::forward<Args>(args)...));
    _keyToId.emplace(std::move(key), id);
    _pending.push_back(id);
    return id;
}

template <typename T>
const T* AssetStore::get(renderer::AssetId id) const
{
    auto it = _assets.find(id);
    if (it == _assets.end())
        return nullptr;

    return std::get_if<T>(&it->second);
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

// --- Explicit instanciation : only the usable types ---
// (necessary because register_asset/get are templates defined in a .cpp)

template renderer::AssetId AssetStore::register_asset<TextureAsset>(const std::string&);
template renderer::AssetId AssetStore::register_asset<FontAsset>(const std::string&);
template renderer::AssetId AssetStore::register_asset<SoundAsset>(const std::string&);
template renderer::AssetId AssetStore::register_asset<MusicAsset>(const std::string&);
template renderer::AssetId AssetStore::register_asset<ShaderAsset>(const std::string&, const std::string&);
template renderer::AssetId AssetStore::register_asset<ModelAsset>(const std::string&);

template const TextureAsset* AssetStore::get<TextureAsset>(renderer::AssetId) const;
template const FontAsset* AssetStore::get<FontAsset>(renderer::AssetId) const;
template const SoundAsset* AssetStore::get<SoundAsset>(renderer::AssetId) const;
template const MusicAsset* AssetStore::get<MusicAsset>(renderer::AssetId) const;
template const ShaderAsset* AssetStore::get<ShaderAsset>(renderer::AssetId) const;
template const ModelAsset* AssetStore::get<ModelAsset>(renderer::AssetId) const;


} // namespace assets
