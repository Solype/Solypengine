#pragma once

#include <raylib.h>
#include "Asset.hpp"
#include <string>

class ShaderAsset : public Asset
{
public:
    ShaderAsset(const std::string& vs, const std::string& fs);
    ~ShaderAsset();
    bool is_valid() const;

private:
    Shader shader{};
};
