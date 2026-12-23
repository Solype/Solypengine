#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

// A building of furnished rooms along a corridor, made from a seed, its walls
// and furniture in blocks that can be shot out one by one. Nothing here knows of entities: Level.cpp shows it.
//
// As bullethell's dungeon, the same seed gives the same building on every
// machine: integers only, no std:: distribution.
namespace tactical {

// 1 unit: 1 cm.
inline constexpr float kBlock = 25.0f;
// From the middle of a wall to the middle of the next one, in blocks.
inline constexpr int kCell = 8;
inline constexpr int kCellsX = 18;
inline constexpr int kCellsY = 14;
// With the walls all around.
inline constexpr glm::ivec3 kBlocks{ kCellsX * kCell + 1, kCellsY * kCell + 1, 14 };
// A doorway in its cell, in blocks: first, last, height.
inline constexpr int kDoorFrom = 2;
inline constexpr int kDoorTo = 6;
inline constexpr int kDoorHeight = 9;
// Windows go from there to a door's height: one climbs through.
inline constexpr int kWindowFrom = 4;
// An opening at the bottom of a wall, high enough for somebody crouched.
inline constexpr int kHatchHeight = 5;
// What somebody standing needs above the floor, in blocks.
inline constexpr int kWalkHeight = 8;

// Walls, then furniture.
enum class Material : std::uint8_t { None, Soft, Hard, Reinforced, Wood, Fabric, Ceramic, Metal };
// Under bullets or a blow.
constexpr bool breaks(Material material)
{
    return material != Material::None && material != Material::Hard && material != Material::Reinforced && material != Material::Metal;
}
// Under a charge.
constexpr bool blows_up(Material material) { return breaks(material) || material == Material::Reinforced; }
// What a block of a light wall takes before it breaks: four of the rifle's
// bullets.
inline constexpr int kWallStrength = 4;
// What a bullet does to a wall, a weapon's own (Weapon::kPunch). Of
// kWallStrength, it breaks a block at once; `reach`: the blocks around that
// take it too, 0 for none, 1 for the four beside...
struct Punch {
    int power = 1;
    int reach = 0;
};

// Furniture is shown by its details, walls by their blocks.
constexpr bool furniture(Material material) { return material >= Material::Wood; }

enum class RoomKind : std::uint8_t { Hall, Corridor, Office, OpenSpace, Meeting, Kitchen, Lounge, Storage, Servers, Restroom, Archive, Lockers };
inline constexpr std::size_t kRoomKinds = 12;
char const *name_of(RoomKind kind);

// The south side, where one comes in, is at y = 0; the building goes to -y.
inline glm::vec3 block_corner(glm::ivec3 block)
{
    return { (static_cast<float>(block.x) - static_cast<float>(kBlocks.x) * 0.5f) * kBlock,
        static_cast<float>(block.y - kBlocks.y) * kBlock, static_cast<float>(block.z) * kBlock };
}
inline glm::vec3 block_center(glm::ivec3 block) { return block_corner(block) + kBlock * 0.5f; }
// The one with that point of its side, which looks along `normal`.
inline glm::ivec3 block_behind(glm::vec3 point, glm::vec3 normal)
{
    return glm::ivec3(glm::floor((point - normal - block_corner({ 0, 0, 0 })) / kBlock));
}
// The middle of a cell, on the floor.
inline glm::vec3 cell_center(glm::ivec2 cell)
{
    glm::vec3 center = block_center({ cell.x * kCell + kCell / 2, cell.y * kCell + kCell / 2, 0 });
    center.z = 0.0f;
    return center;
}

// The one a point is over.
inline glm::ivec2 block_under(glm::vec2 position)
{
    return glm::ivec2(glm::floor((position - glm::vec2(block_corner({ 0, 0, 0 }))) / kBlock));
}

// The middle of a block, on the floor.
inline glm::vec3 on_floor(glm::ivec2 block)
{
    glm::vec3 center = block_center({ block, 0 });
    center.z = 0.0f;
    return center;
}

// What the building is seen as, over its blocks: thinner than they are, and
// for the eyes only (Decor.cpp). Colors: Effects.hpp.
enum class Look : std::uint8_t {
    Oak, Walnut, White, Grey, Dark, Black, Steel, Chrome,
    Blue, Teal, Charcoal, Orange,
    Screen, Green, Azure, Paper, Stone, Porcelain, Mirror,
    BookRed, BookBlue, BookGreen, BookYellow, BookCream, BookBrown,
    Cardboard, Leaf, Clay, Red, Trim, Skirting,
    kCount
};
// A box, in units from the grid's corner. It goes with the blocks: each part
// of it with the block it is in, moved by `held`; or `whole`, with the block
// `held`.
struct Detail {
    glm::vec3 low, high;
    Look look;
    glm::ivec3 held{ 0 };
    bool whole = false;
};

class Building {
public:
    struct Room {
        glm::ivec2 low, high; // in cells, `high` not in it
        RoomKind kind = RoomKind::Office;
    };
    struct Place {
        glm::ivec2 block;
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

    Building() : _blocks(static_cast<std::size_t>(kBlocks.x) * kBlocks.y * kBlocks.z, Material::None),
        _worn(_blocks.size(), 0),
        _in_the_way(static_cast<std::size_t>(kBlocks.x) * kBlocks.y, 0) {}
    // Plan.cpp.
    explicit Building(std::uint32_t seed);

    std::vector<Room> const& rooms() const { return _rooms; }
    std::vector<Place> const& targets() const { return _targets; }
    // Their first block: they take 4 x 4.
    std::vector<glm::ivec2> const& crates() const { return _crates; }
    // Nothing outside.
    Room const *room_at(glm::vec3 position) const;
    // The cell of the south wall with the way in.
    int entrance() const { return _entrance; }

    // None outside.
    Material at(glm::ivec3 block) const;
    void set(glm::ivec3 block, Material material);

    // The first block a ray meets.
    std::optional<Hit> trace(glm::vec3 origin, glm::vec3 direction, float max_distance) const;

    // Where a ray that entered a block at `point` comes out of it.
    struct Exit {
        glm::vec3 point;
        glm::vec3 normal;
    };
    static Exit through(glm::ivec3 block, glm::vec3 point, glm::vec3 direction);

    // A bullet, on the side `normal`: gives the blocks that broke. Furniture
    // doesn't hold, a wall does for a while (kWallStrength).
    std::vector<Block> shoot(glm::ivec3 block, glm::vec3 normal, Punch punch);
    // Takes one out. Nothing for what is hard, or not there.
    std::optional<Block> shoot_out(glm::ivec3 block);
    // Opens what breaks around a block hit on the side `normal`: a window if
    // it is high enough, else a way through for somebody crouched.
    std::vector<Block> breach(glm::ivec3 block, glm::vec3 normal);
    // A hole the size of a head, for a blow.
    std::vector<Block> smash(glm::ivec3 block, glm::vec3 normal);
    // No block in that box, in units.
    bool empty(glm::vec3 low, glm::vec3 high) const;
    // Room to stand in the middle of that block of the floor, inside.
    bool walkable(glm::ivec2 block) const;
    // The points to go through, one straight line after the other, the first
    // one last (pop_back). From and to the nearest places one can stand at;
    // empty if there is no way. `crates`: where they are, to go around.
    std::vector<glm::vec2> path(glm::vec2 from, glm::vec2 to, std::vector<glm::vec2> const& crates = {}) const;
    // Takes out what nothing links to the ground any more.
    std::vector<Block> take_loose();

    // The chunks changed since the last call, as y * kChunksX + x.
    std::vector<int> take_changed();
    // The blocks of a chunk, in as few boxes as a simple merge gives.
    std::vector<Box> boxes(int chunk) const;
    // What is left of the details that hold to a chunk.
    std::vector<Detail> details(int chunk) const;

private:
    static bool inside(glm::ivec3 block);
    static std::size_t index(glm::ivec3 block);
    // Into _by_chunk.
    void sort_details();

    std::vector<Material> _blocks;
    // What each took from bullets.
    std::vector<std::uint8_t> _worn;
    // How many blocks each place of the floor has below kWalkHeight.
    std::vector<std::uint8_t> _in_the_way;
    std::vector<Room> _rooms;
    std::vector<Place> _targets;
    std::vector<glm::ivec2> _crates;
    std::vector<Detail> _details;
    std::array<std::vector<std::uint32_t>, static_cast<std::size_t>(kChunksX * kChunksY)> _by_chunk;
    int _entrance = 0;
    std::array<bool, static_cast<std::size_t>(kChunksX * kChunksY)> _changed{};
};

}
