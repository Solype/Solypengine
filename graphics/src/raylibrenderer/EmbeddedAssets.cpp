#include "graphics/raylibrenderer/EmbeddedAssets.hpp"
#include "graphics/EmbeddedFiles.hpp"
#include "raylib.h"
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace renderer {

namespace {

// A copy raylib can free, with a zero after it.
unsigned char *raylib_copy(unsigned char const *data, std::size_t size)
{
    auto *copy = static_cast<unsigned char *>(MemAlloc(static_cast<unsigned int>(size) + 1));
    if (copy && size > 0)
        std::memcpy(copy, data, size);
    return copy;
}

unsigned char *load_data(char const *path, int *size)
{
    *size = 0;
    if (auto const embedded = assets::find_embedded_file(path)) {
        *size = static_cast<int>(embedded->size());
        return raylib_copy(embedded->data(), embedded->size());
    }
    // Set, the callback replaces raylib's own reading altogether.
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        TraceLog(LOG_WARNING, "FILEIO: [%s] Failed to open file", path);
        return nullptr;
    }
    std::vector<char> const read { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    *size = static_cast<int>(read.size());
    return raylib_copy(reinterpret_cast<unsigned char const *>(read.data()), read.size());
}

char *load_text(char const *path)
{
    int size = 0;
    return reinterpret_cast<char *>(load_data(path, &size));
}

}

void read_embedded_assets()
{
    if (!assets::has_embedded_files())
        return;
    SetLoadFileDataCallback(load_data);
    SetLoadFileTextCallback(load_text);
}

bool asset_exists(std::string const& path)
{
    return assets::find_embedded_file(path) || FileExists(path.c_str());
}

}
