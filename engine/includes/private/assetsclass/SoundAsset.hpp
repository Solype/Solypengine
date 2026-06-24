#pragma once

#include <raylib.h>
#include "Asset.hpp"
#include <string>

class SoundAsset : public Asset
{
public:
    SoundAsset(const std::string& path);
    ~SoundAsset();

    bool is_valid() const;

private:
    Sound sound{};
};
