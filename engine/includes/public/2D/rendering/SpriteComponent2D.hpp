#pragma once

#include <string>

#include <raylib.h>

#include "Render2D.hpp"

class SpriteComponent2D : public Render2D
{
public:
    virtual ~SpriteComponent2D();
    virtual void render() override;

    bool load_texture(const std::string& path);
    Texture2D& get_texture();
private:

    Texture2D texture{};
    bool loaded = false;
    size_t renderer_id;
};
