#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Files built into the executable, by the path the code asks for
// ("./games/Robot.glb"): what a packaged game ships instead of a directory
// (solypengine_embed_files, cmake/Package.cmake). None in the other builds.
// What reads files looks here first.
namespace assets {

// The bytes stay where they are, and a zero follows them. Returns true, for
// a static to be initialized with.
bool embed_file(std::string path, unsigned char const *begin, unsigned char const *end);

bool has_embedded_files();
std::optional<std::span<unsigned char const>> find_embedded_file(std::string const& path);
// The names of those right in `directory`.
std::vector<std::string> embedded_files_in(std::string const& directory);

}
