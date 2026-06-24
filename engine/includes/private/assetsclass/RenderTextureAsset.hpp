#pragma once

#include <raylib.h>
#include "Asset.hpp"

class RenderTextureAsset : public Asset
{
public:
    RenderTextureAsset(int width, int height);
    ~RenderTextureAsset();
    bool is_valid() const override;

private:
    RenderTexture2D renderTexture{};
};
