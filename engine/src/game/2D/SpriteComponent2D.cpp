#include "public/2D/SpriteComponent2D.hpp"
#include "private/game/Renderer.hpp"

SpriteComponent2D::~SpriteComponent2D()
{
    if (loaded) {
        UnloadTexture(texture);
    }
}

void SpriteComponent2D::begin_to_play()
{
    renderer_id = getRenderer()->register_to_render([this](){
        if (!this->loaded) {
            return;
        }
        
        Vector2 position = this->get_world_position();

        DrawTextureEx(
            this->texture,
            position,
            this->get_world_rotation(),
            this->get_world_scale().x,
            WHITE
        );
    });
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
