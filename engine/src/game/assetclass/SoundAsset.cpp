#include "private/game/assetsclass/SoundAsset.hpp"

SoundAsset::SoundAsset(const std::string& path)
{
    sound = LoadSound(path.c_str());
}

SoundAsset::~SoundAsset()
{
    if (is_valid())
        UnloadSound(sound);
}

bool SoundAsset::is_valid() const
{
    return sound.stream.buffer != nullptr;
}
