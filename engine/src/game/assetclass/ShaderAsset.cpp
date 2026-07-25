#include "private/graphics/assetsclass/ShaderAsset.hpp"

ShaderAsset::ShaderAsset(const std::string& vs, const std::string& fs)
{
    shader = LoadShader(
        vs.empty() ? nullptr : vs.c_str(),
        fs.empty() ? nullptr : fs.c_str()
    );
}

ShaderAsset::~ShaderAsset()
{
    if (shader.id != 0)
        UnloadShader(shader);
}

bool ShaderAsset::is_valid() const
{
    return shader.id != 0;
}
