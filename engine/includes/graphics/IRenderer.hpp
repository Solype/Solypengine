#pragma once

#include <functional>
#include <glm/glm.hpp>
#include <string>
#include "RenderId.hpp"

using Vec2 = glm::vec2;
// using Color = glm:

namespace renderer {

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
