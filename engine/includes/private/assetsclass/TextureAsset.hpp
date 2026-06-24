#pragma once

#include <raylib.h>
#include "Asset.hpp"
#include <string>

class TextureAsset : public Asset
{
public:
    TextureAsset(const std::string& path)
    {
        texture = LoadTexture(path.c_str());
    }

    ~TextureAsset()
    {
        if (texture.id != 0)
            UnloadTexture(texture);
    }

    const Texture2D& get() const { return texture; }

    int width() const { return texture.width; }
    int height() const { return texture.height; }

    bool is_valid() const { return texture.id != 0; }

private:
    Texture2D texture{};
};
