#include "private/graphics/assetsclass/RenderTextureAsset.hpp"

RenderTextureAsset::RenderTextureAsset(int width, int height)
{
    renderTexture = LoadRenderTexture(width, height);
}

RenderTextureAsset::~RenderTextureAsset()
{
    if (renderTexture.id != 0)
        UnloadRenderTexture(renderTexture);
}

bool RenderTextureAsset::is_valid() const
{
    return renderTexture.id != 0;
}
