#pragma once

#include <raylib.h>
#include "Asset.hpp"
#include <string>

class MusicAsset : public Asset
{
public:
    MusicAsset(const std::string& path);
    ~MusicAsset();
    bool is_valid() const;

private:
    Music music{};
};
