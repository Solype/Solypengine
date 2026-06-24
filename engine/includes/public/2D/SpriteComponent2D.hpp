#pragma once

#include <string>

#include <raylib.h>

#include "Transform2D.hpp"

class SpriteComponent2D : public Transform2D
{
public:
    SpriteComponent2D();
    virtual ~SpriteComponent2D();

    virtual void begin_to_play() override;
    virtual void tick(float deltaTime) override;

    bool load_texture(const std::string& path);

    Texture2D& get_texture();

private:
    Texture2D texture{};
    bool loaded = false;
};
