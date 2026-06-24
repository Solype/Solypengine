#include "public/2D/SpriteComponent2D.hpp"

SpriteComponent2D::SpriteComponent2D()
{
}

SpriteComponent2D::~SpriteComponent2D()
{
    if (loaded) {
        UnloadTexture(texture);
    }
}

void SpriteComponent2D::begin_to_play()
{
}

void SpriteComponent2D::tick(float deltaTime)
{  
    if (!loaded) {
        return;
    }
    
    Vector2 position = get_world_position();
    printf("coucou %f %f\n", position.x, position.y);

    DrawTextureEx(
        texture,
        position,
        get_world_rotation(),
        get_world_scale().x,
        WHITE
    );
}

bool SpriteComponent2D::load_texture(const std::string& path)
{
    texture = LoadTexture(path.c_str());

    loaded = texture.id != 0;

    return loaded;
}

Texture2D& SpriteComponent2D::get_texture()
{
    return texture;
}
