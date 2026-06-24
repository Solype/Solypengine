#pragma once

#include <raylib.h>
#include "Asset.hpp"
#include <string>

class FontAsset : public Asset
{
public:
    FontAsset(const std::string& path);
    ~FontAsset();
    int baseSize() const;
    bool is_valid() const override;

private:
    Font font{};
};
