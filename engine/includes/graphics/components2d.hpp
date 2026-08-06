#pragma once

#include <string>
#include <glm/glm.hpp>
#include "RenderId.hpp"
#include "Color.hpp"

namespace components2d {

class Sprite {
public:
    Sprite();
    Sprite(renderer::AssetId texture, renderer::ObjectRenderId render_handle);
    ~Sprite() = default;

    renderer::AssetId get_texture() const;
    void set_texture(renderer::AssetId texture);

    renderer::ObjectRenderId get_render_handle() const;
    void set_render_handle(renderer::ObjectRenderId handle);

    glm::vec2 get_origin() const;
    void set_origin(glm::vec2 origin);

    renderer::Color get_tint() const;
    void set_tint(renderer::Color tint);

    int get_layer() const;
    void set_layer(int layer);

    bool is_dirty() const;
    void reset_dirty();

private:
    renderer::AssetId _texture;
    renderer::ObjectRenderId _render_handle;
    glm::vec2 _origin{0.0f, 0.0f};
    renderer::Color _tint = renderer::Color::White;
    int _layer = 0;
    bool _is_dirty = true;
};

class Rect {
public:
    Rect();
    Rect(glm::vec2 size, renderer::ObjectRenderId render_handle);
    ~Rect() = default;

    glm::vec2 get_size() const;
    void set_size(glm::vec2 size);

    renderer::ObjectRenderId get_render_handle() const;
    void set_render_handle(renderer::ObjectRenderId handle);

    renderer::Color get_color() const;
    void set_color(renderer::Color color);

    int get_layer() const;
    void set_layer(int layer);

    bool is_dirty() const;
    void reset_dirty();

private:
    glm::vec2 _size{32.f, 32.f};
    renderer::ObjectRenderId _render_handle;
    renderer::Color _color = renderer::Color::White;
    int _layer = 0;
    bool _is_dirty = true;
};

class Circle {
public:
    Circle();
    Circle(float radius, renderer::ObjectRenderId render_handle);
    ~Circle() = default;

    float get_radius() const;
    void set_radius(float radius);

    renderer::ObjectRenderId get_render_handle() const;
    void set_render_handle(renderer::ObjectRenderId handle);

    renderer::Color get_color() const;
    void set_color(renderer::Color color);

    int get_layer() const;
    void set_layer(int layer);

    bool is_dirty() const;
    void reset_dirty();

private:
    float _radius = 16.f;
    renderer::ObjectRenderId _render_handle;
    renderer::Color _color = renderer::Color::White;
    int _layer = 0;
    bool _is_dirty = true;
};

class Text {
public:
    Text();
    Text(std::string content, renderer::AssetId font, renderer::ObjectRenderId render_handle);
    ~Text() = default;

    const std::string& get_content() const;
    void set_content(std::string content);

    renderer::AssetId get_font() const;
    void set_font(renderer::AssetId font);

    renderer::ObjectRenderId get_render_handle() const;
    void set_render_handle(renderer::ObjectRenderId handle);

    float get_size() const;
    void set_size(float size);

    renderer::Color get_color() const;
    void set_color(renderer::Color color);

    int get_layer() const;
    void set_layer(int layer);

    bool is_dirty() const;
    void reset_dirty();

private:
    std::string _content;
    renderer::AssetId _font;
    renderer::ObjectRenderId _render_handle;
    float _size = 16.f;
    renderer::Color _color = renderer::Color::White;
    int _layer = 0;
    bool _is_dirty = true;
};

class Visibility {
public:
    Visibility();
    explicit Visibility(bool visible);
    ~Visibility() = default;

    bool get_visible() const;
    void set_visible(bool visible);

    bool is_dirty() const;
    void reset_dirty();

private:
    bool _visible = true;
    bool _is_dirty = true;
};

} // namespace components2d
