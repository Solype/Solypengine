#include "private/graphics/assetsclass/MusicAsset.hpp"

MusicAsset::MusicAsset(const std::string& path)
{
    music = LoadMusicStream(path.c_str());
}

MusicAsset::~MusicAsset()
{
    if (music.ctxData != nullptr)
        UnloadMusicStream(music);
}

bool MusicAsset::is_valid() const
{
    return music.ctxData != nullptr;
}

