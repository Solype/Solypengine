#include "graphics/EmbeddedFiles.hpp"
#include <filesystem>
#include <map>
#include <utility>

namespace {

// In a function: filled by other files' statics.
std::map<std::string, std::span<unsigned char const>>& files()
{
    static std::map<std::string, std::span<unsigned char const>> all;
    return all;
}

// "./games/../games/Robot.glb" and "games/Robot.glb" are the same one.
std::string key_of(std::string const& path)
{
    return std::filesystem::path(path).lexically_normal().generic_string();
}

}

bool assets::embed_file(std::string path, unsigned char const *begin, unsigned char const *end)
{
    files()[key_of(path)] = { begin, end };
    return true;
}

bool assets::has_embedded_files()
{
    return !files().empty();
}

std::optional<std::span<unsigned char const>> assets::find_embedded_file(std::string const& path)
{
    auto const found = files().find(key_of(path));
    if (found == files().end())
        return std::nullopt;
    return found->second;
}

std::vector<std::string> assets::embedded_files_in(std::string const& directory)
{
    std::vector<std::string> names;
    std::string const key = key_of(directory + "/");
    for (auto const& [path, bytes] : files())
        if (path.starts_with(key) && path.find('/', key.size()) == std::string::npos)
            names.push_back(path.substr(key.size()));
    return names;
}
