#pragma once

#include <functional>
#include <map>
#include <unordered_set>
#include <glm/glm.hpp>

using Vec2 = glm::vec2;
// using Color = glm:


class AssetId {
public:
    explicit AssetId(std::size_t id) : _id(id) {}

    inline bool operator==(const AssetId& other) const { return _id ==  other._id; };
    inline std::size_t value() const { return _id; }

private:
    std::size_t _id;
};

// Pour l'utiliser dans unordered_map/unordered_set
namespace std {
    template<> struct hash<AssetId> {
        std::size_t operator()(const AssetId& id) const {
            return std::hash<std::size_t>{}(id.value());
        }
    };
}

class IRenderer {
public:
    virtual ~IRenderer() = default;

    virtual void beginFrame() = 0;
    virtual void endFrame() = 0;

    // virtual void addRect(Vec2 position, Vec2 size, Color color) = 0;
    virtual void addSprite(Vec2 position, AssetId texture, float rotation = 0.f) = 0;
    // virtual void addText(...) = 0;

    virtual void render() = 0; // pas const si ça mute l'état interne (buffer de commandes)
};
