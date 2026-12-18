#pragma once

#include <string>

namespace renderer {

// Makes raylib's loaders read the files built into the executable
// (assets::find_embedded_file) before those on disk. Does nothing if there
// are none.
void read_embedded_assets();

// Whether `path` can be read, built in or on disk.
bool asset_exists(std::string const& path);

}
