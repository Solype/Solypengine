#pragma once

#include <functional>
#include <map>
#include <unordered_set>
#include <glm/glm.hpp>
#include <string>
#include "Color.hpp"

using Vec2 = glm::vec2;
// using Color = glm:

namespace renderer {


class RenderId {
public:
    explicit RenderId(::std::size_t id) : _id(id) {}

    inline bool operator==(const RenderId& other) const { return _id ==  other._id; };
    inline ::std::size_t value() const { return _id; }

private:
    ::std::size_t _id;
};

class AssetId : public RenderId {
    explicit AssetId(::std::size_t id) : RenderId(id) {}
};
class ObjectRenderId : public RenderId{
    explicit ObjectRenderId(::std::size_t id) : RenderId(id) {}
};



class IRenderer {
public:
    virtual ~IRenderer() = default;

    virtual void beginFrame() = 0;
    virtual void endFrame() = 0;

    // Assets
    virtual AssetId add_texture(std::string const &path) = 0;
    virtual AssetId add_font(std::string const &path) = 0;
    virtual void remove_texture(AssetId id) = 0;
    virtual void remove_font(AssetId id) = 0;

    // Sprites
    virtual ObjectRenderId add_sprite(Vec2 position, AssetId texture, float rotation = 0.f) = 0;
    virtual void update_2D_object_location(ObjectRenderId id, Vec2 position, float rotation = 0.f) = 0;

    // Rects
    virtual ObjectRenderId add_rect(Vec2 position, Vec2 size, Color color, float rotation = 0.f) = 0;
    virtual void update_rect(ObjectRenderId id, Vec2 position, Vec2 size, Color color, float rotation = 0.f) = 0;

    // Text
    virtual ObjectRenderId add_text(Vec2 position, std::string const &text, AssetId font, float size = 16.f, Color color = Color::White) = 0;
    virtual void update_text(ObjectRenderId id, std::string const &text, Vec2 position) = 0;

    // Commun à tous les types d'objets
    virtual void remove_object(ObjectRenderId id) = 0;

    virtual void render() = 0;
};
};


// Pour l'utiliser dans unordered_map/unordered_set
namespace std {
    template<> struct hash<renderer::AssetId> {
        ::std::size_t operator()(const renderer::AssetId& id) const {
            return ::std::hash<::std::size_t>{}(id.value());
        }
    };
}