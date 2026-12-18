#pragma once

#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

// A dungeon of rooms and corridors, south of the arena, made from a seed.
//
// Only the seed goes over the network (ArenaState::dungeon_seed): the
// server and every client build the same walls from it (DungeonSystem), so
// generate_dungeon must give the same result on every machine. Integers
// only, and no std:: distribution: what those return depends on the
// standard library.
namespace bullethell {

// In cells. Odd: the entrance is the middle column, in front of the start.
inline constexpr int kDungeonSize = 23;
// In world units. Wide enough for the camera, behind and above the player,
// to see over the walls into a corridor.
inline constexpr float kDungeonCell = 100.0f;
// The world y of its north side, where the entrance is: past the arena's
// southernmost pillar, and near enough to be seen from the start (the
// camera looks down, the top of the screen is ~550 units ahead).
inline constexpr float kDungeonTop = -360.0f;

// A block of wall, in cells.
struct DungeonWall {
    int x, y, width, height;
};

struct DungeonLayout {
    // By row, kDungeonSize x kDungeonSize: 1 where one can walk.
    std::vector<std::uint8_t> floor;
    std::vector<DungeonWall> walls;

    bool is_floor(int x, int y) const
    {
        return x >= 0 && y >= 0 && x < kDungeonSize && y < kDungeonSize
            && floor[static_cast<std::size_t>(y * kDungeonSize + x)] != 0;
    }
};

// Every floor cell can be reached from the entrance.
DungeonLayout generate_dungeon(std::uint32_t seed);

// A new seed, never 0 (no dungeon).
std::uint32_t random_dungeon_seed();

// Where the corner (x, y) of the grid is in the world.
inline glm::vec2 dungeon_corner(int x, int y)
{
    return { (static_cast<float>(x) - kDungeonSize * 0.5f) * kDungeonCell,
        kDungeonTop - static_cast<float>(y) * kDungeonCell };
}

bool inside_dungeon(glm::vec2 position);

// Side, in cells, of the squares the walls are drawn by.
inline constexpr int kDungeonChunkCells = 8;

// The walls to draw, `height` high: one CuboidChunk per square of
// kDungeonChunkCells cells holding walls (a block goes with the square of
// its first cell), in world positions, for entities at the origin. The
// renderers cull a chunk as one, instead of every wall.
std::vector<components3d::CuboidChunk> dungeon_wall_chunks(DungeonLayout const& layout, float height,
    renderer::Color color);

// Whether a square of half side `margin` around `position` touches the
// dungeon anywhere but on its floor.
bool blocked_by_dungeon(DungeonLayout const& layout, glm::vec2 position, float margin);

// Resource: the dungeon that is built. `seed` 0: none.
struct Dungeon {
    std::uint32_t seed = 0;
    DungeonLayout layout;
};

}
