#include "graphics/components2d.hpp"
#include "graphics/Color.hpp"
#include <utility>

namespace components2d {

// ----- Sprite -----

Sprite::Sprite(renderer::AssetId texture, renderer::ObjectRenderId render_handle)
    : _texture(texture), _render_handle(render_handle)
{
}

renderer::AssetId Sprite::get_texture() const
{
    return _texture;
}

void Sprite::set_texture(renderer::AssetId texture)
{
    _texture = texture;
    _is_dirty = true;
}

renderer::ObjectRenderId Sprite::get_render_handle() const
{
    return _render_handle;
}

void Sprite::set_render_handle(renderer::ObjectRenderId handle)
{
    _render_handle = handle;
    _is_dirty = true;
}

glm::vec2 Sprite::get_origin() const
{
    return _origin;
}

void Sprite::set_origin(glm::vec2 origin)
{
    _origin = origin;
    _is_dirty = true;
}

renderer::Color Sprite::get_tint() const
{
    return _tint;
}

void Sprite::set_tint(renderer::Color tint)
{
    _tint = tint;
    _is_dirty = true;
}

int Sprite::get_layer() const
{
    return _layer;
}

void Sprite::set_layer(int layer)
{
    _layer = layer;
    _is_dirty = true;
}

bool Sprite::is_dirty() const
{
    return _is_dirty;
}

void Sprite::reset_dirty()
{
    _is_dirty = false;
}

// ----- Rect -----


Rect::Rect(glm::vec2 size, renderer::ObjectRenderId render_handle)
    : _size(size), _render_handle(render_handle)
{
}

glm::vec2 Rect::get_size() const
{
    return _size;
}

void Rect::set_size(glm::vec2 size)
{
    _size = size;
    _is_dirty = true;
}

renderer::ObjectRenderId Rect::get_render_handle() const
{
    return _render_handle;
}

void Rect::set_render_handle(renderer::ObjectRenderId handle)
{
    _render_handle = handle;
    _is_dirty = true;
}

renderer::Color Rect::get_color() const
{
    return _color;
}

void Rect::set_color(renderer::Color color)
{
    _color = color;
    _is_dirty = true;
}

int Rect::get_layer() const
{
    return _layer;
}

void Rect::set_layer(int layer)
{
    _layer = layer;
    _is_dirty = true;
}

bool Rect::is_dirty() const
{
    return _is_dirty;
}

void Rect::reset_dirty()
{
    _is_dirty = false;
}

// ----- Circle -----

Circle::Circle(float radius, renderer::Color color)
    : _radius(radius), _color(color)
{
}

float Circle::get_radius() const
{
    return _radius;
}

void Circle::set_radius(float radius)
{
    _radius = radius;
    _is_dirty = true;
}

// renderer::ObjectRenderId Circle::get_render_handle() const
// {
//     return _render_handle;
// }

// void Circle::set_render_handle(renderer::ObjectRenderId handle)
// {
//     _render_handle = handle;
//     _is_dirty = true;
// }

renderer::Color Circle::get_color() const
{
    return _color;
}

void Circle::set_color(renderer::Color color)
{
    _color = color;
    _is_dirty = true;
}

int Circle::get_layer() const
{
    return _layer;
}

void Circle::set_layer(int layer)
{
    _layer = layer;
    _is_dirty = true;
}

bool Circle::is_dirty() const
{
    return _is_dirty;
}

void Circle::reset_dirty()
{
    _is_dirty = false;
}

// ----- Text -----

Text::Text(std::string content, renderer::AssetId font, renderer::ObjectRenderId render_handle)
    : _content(std::move(content)), _font(font), _render_handle(render_handle)
{
}

const std::string& Text::get_content() const
{
    return _content;
}

void Text::set_content(std::string content)
{
    _content = std::move(content);
    _is_dirty = true;
}

renderer::AssetId Text::get_font() const
{
    return _font;
}

void Text::set_font(renderer::AssetId font)
{
    _font = font;
    _is_dirty = true;
}

renderer::ObjectRenderId Text::get_render_handle() const
{
    return _render_handle;
}

void Text::set_render_handle(renderer::ObjectRenderId handle)
{
    _render_handle = handle;
    _is_dirty = true;
}

float Text::get_size() const
{
    return _size;
}

void Text::set_size(float size)
{
    _size = size;
    _is_dirty = true;
}

renderer::Color Text::get_color() const
{
    return _color;
}

void Text::set_color(renderer::Color color)
{
    _color = color;
    _is_dirty = true;
}

int Text::get_layer() const
{
    return _layer;
}

void Text::set_layer(int layer)
{
    _layer = layer;
    _is_dirty = true;
}

bool Text::is_dirty() const
{
    return _is_dirty;
}

void Text::reset_dirty()
{
    _is_dirty = false;
}

// ----- Visibility -----

Visibility::Visibility() = default;

Visibility::Visibility(bool visible)
    : _visible(visible)
{
}

bool Visibility::get_visible() const
{
    return _visible;
}

void Visibility::set_visible(bool visible)
{
    _visible = visible;
    _is_dirty = true;
}

bool Visibility::is_dirty() const
{
    return _is_dirty;
}

void Visibility::reset_dirty()
{
    _is_dirty = false;
}

} // namespace components2d
