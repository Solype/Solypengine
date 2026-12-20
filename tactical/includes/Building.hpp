#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

// A building of rooms, made from a seed, its walls in blocks that can be shot
// out one by one. Nothing here knows of entities: Level.cpp shows it.
//
// As bullethell's dungeon, the same seed gives the same building on every
// machine: integers only, no std:: distribution.
namespace tactical {

// 1 unit: 1 cm.
inline constexpr float kBlock = 25.0f;
// From the middle of a wall to the middle of the next one, in blocks.
inline constexpr int kCell = 8;
inline constexpr int kCellsX = 12;
inline constexpr int kCellsY = 10;
// With the walls all around.
inline constexpr glm::ivec3 kBlocks{ kCellsX * kCell + 1, kCellsY * kCell + 1, 10 };
// A doorway in its cell, in blocks: first, last, height.
inline constexpr int kDoorFrom = 2;
inline constexpr int kDoorTo = 6;
inline constexpr int kDoorHeight = 8;

enum class Material : std::uint8_t { None, Soft, Hard };

// The south side, where one comes in, is at y = 0; the building goes to -y.
inline glm::vec3 block_corner(glm::ivec3 block)
{
    return { (static_cast<float>(block.x) - static_cast<float>(kBlocks.x) * 0.5f) * kBlock,
        static_cast<float>(block.y - kBlocks.y) * kBlock, static_cast<float>(block.z) * kBlock };
}
inline glm::vec3 block_center(glm::ivec3 block) { return block_corner(block) + kBlock * 0.5f; }
// The middle of a cell, on the floor.
inline glm::vec3 cell_center(glm::ivec2 cell)
{
    glm::vec3 center = block_center({ cell.x * kCell + kCell / 2, cell.y * kCell + kCell / 2, 0 });
    center.z = 0.0f;
    return center;
}

class Building {
public:
    struct Room {
        glm::ivec2 low, high; // in cells, `high` not in it
    };
    struct Place {
        glm::ivec2 cell;
        int turn = 0; // eighths of a turn
    };
    struct Block {
        glm::ivec3 at;
        Material material;
    };
    struct Box {
        glm::ivec3 low, size;
        Material material;
    };
    struct Hit {
        glm::ivec3 block;
        Material material;
        float distance;
        glm::vec3 point;
        glm::vec3 normal;
    };

    // Squares of kCell x kCell blocks, shown and put together again as one.
    static constexpr int kChunksX = kCellsX + 1;
    static constexpr int kChunksY = kCellsY + 1;

    Building() : _blocks(static_cast<std::size_t>(kBlocks.x) * kBlocks.y * kBlocks.z, Material::None) {}
    explicit Building(std::uint32_t seed);

    std::vector<Room> const& rooms() const { return _rooms; }
    std::vector<Place> const& targets() const { return _targets; }
    std::vector<glm::ivec2> const& crates() const { return _crates; }
    // The cell of the south wall with the way in.
    int entrance() const { return _entrance; }

    // None outside.
    Material at(glm::ivec3 block) const;
    void set(glm::ivec3 block, Material material);

    // The first block a ray meets.
    std::optional<Hit> trace(glm::vec3 origin, glm::vec3 direction, float max_distance) const;

    // Takes one out. Nothing for what is hard, or not there.
    std::optional<Block> shoot_out(glm::ivec3 block);
    // Opens a doorway in a soft wall, around a block hit on the side `normal`.
    std::vector<Block> breach(glm::ivec3 block, glm::vec3 normal);
    // Takes out what nothing links to the ground any more.
    std::vector<Block> take_loose();

    // The chunks changed since the last call, as y * kChunksX + x.
    std::vector<int> take_changed();
    // The blocks of a chunk, in as few boxes as a simple merge gives.
    std::vector<Box> boxes(int chunk) const;

private:
    static bool inside(glm::ivec3 block);
    static std::size_t index(glm::ivec3 block);

    std::vector<Material> _blocks;
    std::vector<Room> _rooms;
    std::vector<Place> _targets;
    std::vector<glm::ivec2> _crates;
    int _entrance = 0;
    std::array<bool, static_cast<std::size_t>(kChunksX * kChunksY)> _changed{};
};

}
