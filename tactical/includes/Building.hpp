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
// From one floor to the next, the slab between them (its last block) included.
inline constexpr int kStorey = 14;
inline constexpr int kMaxStoreys = 3;
inline constexpr float kStoreyHeight = static_cast<float>(kStorey) * kBlock;
inline constexpr glm::ivec3 kBlocks{ kCellsX * kCell + 1, kCellsY * kCell + 1, kMaxStoreys * kStorey };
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

// Walls (most are Reinforced: a charge opens them, bullets don't), floors that
// break (boards, trapdoors, and the beams that hold them), what closes some
// doors, then furniture, then what stairs are made of.
enum class Material : std::uint8_t { None, Soft, Hard, Reinforced, Floor, Hatch, Beam, Barricade, Wood, Fabric, Ceramic, Metal, Stairs };
// Under bullets or a blow.
constexpr bool breaks(Material material)
{
    return material != Material::None && material != Material::Hard && material != Material::Reinforced && material != Material::Beam && material != Material::Metal && material != Material::Stairs;
}
// Holds for a few bullets, see kWallStrength.
constexpr bool wears(Material material) { return material == Material::Soft || material == Material::Floor || material == Material::Hatch || material == Material::Barricade; }
// Under a charge.
constexpr bool blows_up(Material material) { return breaks(material) || material == Material::Reinforced; }
// What a block of a light wall takes before it breaks: four of the rifle's
// bullets.
inline constexpr int kWallStrength = 4;
// What a bullet does to a wall, a weapon's own (Gun::punch). Of
// kWallStrength, it breaks a block at once; `reach`: the blocks around that
// take it too, 0 for none, 1 for the four beside...
struct Punch {
    int power = 1;
    int reach = 0;
};

// Furniture and stairs are shown by their details, walls by their blocks.
constexpr bool furniture(Material material) { return material >= Material::Wood; }

// A trapdoor's side, wide enough to fall through; boards between two beams
// aren't.
inline constexpr int kTrapdoor = 5;
inline constexpr int kBetweenBeams = 2;

// How thick a barricade is, in the middle of its blocks: far less than a wall,
// for one to see it is a way through.
inline constexpr float kBarricade = 8.0f;
// Its finish: the axis it is thin along.
constexpr std::uint8_t barricade_finish(bool along_x) { return along_x ? 1 : 0; }

enum class RoomKind : std::uint8_t { Hall, Corridor, Office, OpenSpace, Meeting, Kitchen, Lounge, Storage, Servers, Restroom, Archive, Lockers, Stairs };
inline constexpr std::size_t kRoomKinds = 13;
char const *name_of(RoomKind kind);
// Whether the floor of such a room breaks, over another storey: wood and
// carpet do, tiles and concrete don't.
constexpr bool light_floor(RoomKind kind)
{
    return kind == RoomKind::Office || kind == RoomKind::Meeting || kind == RoomKind::Lounge || kind == RoomKind::OpenSpace;
}

// The south side, where one comes in, is at y = 0; the building goes to -y.
inline glm::vec3 block_corner(glm::ivec3 block)
{
    return { (static_cast<float>(block.x) - static_cast<float>(kBlocks.x) * 0.5f) * kBlock,
        static_cast<float>(block.y - kBlocks.y) * kBlock, static_cast<float>(block.z) * kBlock };
}
// The corners of what is solid in `size` blocks from `low`.
struct Solid {
    glm::vec3 low, high;
};
inline Solid solid_of(glm::ivec3 low, glm::ivec3 size, Material material, std::uint8_t finish)
{
    Solid solid{ block_corner(low), block_corner(low + size) };
    if (material == Material::Barricade) {
        int const axis = finish % 2;
        solid.low[axis] += (kBlock - kBarricade) * 0.5f;
        solid.high[axis] = solid.low[axis] + kBarricade;
    }
    return solid;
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
inline glm::vec3 on_floor(glm::ivec2 block, int storey = 0)
{
    glm::vec3 center = block_center({ block, 0 });
    center.z = static_cast<float>(storey) * kStoreyHeight;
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
    Step, TilePanel, BlueTilePanel, WoodPanel,
    Batten, // the only one a barricade holds
    WoodFloor, DarkFloor, CarpetFloor, KitchenFloor, RestroomFloor, HallFloor, CorridorFloor, ServerFloor, BareFloor, Ceiling, Trapdoor,
    kCount
};
// A box, in units from the grid's corner. It goes with the blocks: each part
// of it with the block it is in, moved by `held`; or `whole`, with all the
// blocks from `held` to `held_to`.
struct Detail {
    glm::vec3 low, high;
    Look look;
    glm::ivec3 held{ 0 };
    bool whole = false;
    // Less than `held`: that one alone.
    glm::ivec3 held_to{ -1 };
};

class Building {
public:
    struct Room {
        glm::ivec2 low, high; // in cells, `high` not in it
        RoomKind kind = RoomKind::Office;
        int storey = 0;
    };
    struct Place {
        glm::ivec2 block;
        int turn = 0; // eighths of a turn
        int storey = 0;
    };
    struct Door {
        glm::ivec2 middle; // the block
        bool along_x;      // its wall
        int storey = 0;
        bool barricaded = false;
    };
    // A door as a room sees it: its middle, on the floor, and the way in.
    struct Doorway {
        glm::vec3 at;
        glm::vec2 way;
    };
    // Where to stand, and what to keep an eye on from there.
    struct Post {
        glm::vec3 feet;
        glm::vec3 watched;
    };
    // Two flights side by side with a wall between, and a landing half way: up
    // along `way`, back to right over the start. The same on every storey.
    struct Stairs {
        glm::ivec2 low, high; // blocks, `high` not in it
        int along = 0;        // the axis of the flights
        int way = 1;
    };
    static constexpr int kFlight = 14;
    static constexpr int kLanding = 6;
    static constexpr int kFlightWidth = 7;
    struct Block {
        glm::ivec3 at;
        Material material;
        std::uint8_t finish = 0;
    };
    struct Box {
        glm::ivec3 low, size;
        Material material;
        std::uint8_t finish;
    };
    struct Hit {
        glm::ivec3 block;
        Material material;
        float distance;
        glm::vec3 point;
        glm::vec3 normal;
    };

    // Squares of kCell x kCell blocks of a storey, shown and put together
    // again as one.
    static constexpr int kChunksX = kCellsX + 1;
    static constexpr int kChunksY = kCellsY + 1;
    static constexpr int kChunks = kChunksX * kChunksY * kMaxStoreys;

    Building() : _blocks(static_cast<std::size_t>(kBlocks.x) * kBlocks.y * kBlocks.z, Material::None),
        _worn(_blocks.size(), 0),
        _finish(_blocks.size(), 0),
        _in_the_way(static_cast<std::size_t>(kBlocks.x) * kBlocks.y * kMaxStoreys, 0),
        _open(_in_the_way.size(), false),
        _parts(static_cast<std::size_t>(kBlocks.x) * kBlocks.y, Part::None) {}
    // Plan.cpp.
    explicit Building(std::uint32_t seed);

    std::vector<Room> const& rooms() const { return _rooms; }
    std::vector<Place> const& targets() const { return _targets; }
    std::vector<Door> const& doors() const { return _doors; }
    // Of a room, the nearest to `from` first.
    std::vector<Doorway> doors_of(Room const& room, glm::vec3 from) const;
    int storeys() const { return _storeys; }
    std::vector<Stairs> const& stairs() const { return _stairs; }
    // Whether that cell is inside, rather than a yard or the street.
    bool covers(glm::ivec2 cell) const;
    // Their first block, z being the storey: they take 4 x 4.
    std::vector<glm::ivec3> const& crates() const { return _crates; }
    // Their first block, z being the storey they are the floor of.
    std::vector<glm::ivec3> const& trapdoors() const { return _trapdoors; }
    // Nothing outside.
    Room const *room_at(glm::vec3 position) const;
    // The cell of the south wall with the way in.
    int entrance() const { return _entrance; }

    // None outside.
    Material at(glm::ivec3 block) const;
    // `finish`: which of the looks of its material, see color_of.
    void set(glm::ivec3 block, Material material, std::uint8_t finish = 0);
    std::uint8_t finish_at(glm::ivec3 block) const;

    // The first block a ray meets.
    std::optional<Hit> trace(glm::vec3 origin, glm::vec3 direction, float max_distance) const;

    // Where a ray that entered a block at `point` comes out of it.
    struct Exit {
        glm::vec3 point;
        glm::vec3 normal;
    };
    Exit through(glm::ivec3 block, glm::vec3 point, glm::vec3 direction) const;

    // A bullet, on the side `normal`: gives the blocks that broke. Furniture
    // doesn't hold, a wall does for a while (kWallStrength).
    std::vector<Block> shoot(glm::ivec3 block, glm::vec3 normal, Punch punch);
    // Takes one out. Nothing for what is hard, or not there.
    std::optional<Block> shoot_out(glm::ivec3 block);
    // Opens what breaks around a block hit on the side `normal`: a window if
    // it is high enough, else a way through for somebody crouched. In a floor:
    // the boards between the beams, or the whole trapdoor.
    std::vector<Block> breach(glm::ivec3 block, glm::vec3 normal);
    // A hole the size of a head, for a blow.
    std::vector<Block> smash(glm::ivec3 block, glm::vec3 normal);
    // Of a beam, the boards or the trapdoor it holds, if any is left; else that
    // block. What covers them doesn't show which is which.
    glm::ivec3 board_beside(glm::ivec3 block) const;
    // Over the hole of a trapdoor.
    bool falls(glm::vec3 feet) const;
    // No block in that box, in units.
    bool empty(glm::vec3 low, glm::vec3 high) const;
    // How high the stairs are under feet that are on them, or close to.
    std::optional<float> stairs_under(glm::vec3 feet) const;
    // What feet are held up by where blocks alone wouldn't: the stairs, and the
    // beams on both sides of missing boards, where they would sink in.
    std::optional<float> footing(glm::vec3 feet) const;
    // The floor, or the stairs, nearest to feet inside; under a trapdoor's
    // hole, that of the storey below.
    float floor_under(glm::vec3 feet) const;
    // Where that is for what follows: a block, and the storey as z. A flight of
    // stairs is of the storey it leaves from.
    glm::ivec3 spot_of(glm::vec3 feet) const;
    // Room to stand in the middle of that block of the floor, inside.
    bool walkable(glm::ivec3 spot) const;
    // The next one that way, which may be of another storey, off the stairs.
    glm::ivec3 beside(glm::ivec3 spot, glm::ivec2 way) const;
    // The points to go through, one straight line after the other, the first
    // one last (pop_back). From and to the nearest places one can stand at;
    // empty if there is no way. `crates`: where they are, to go around.
    std::vector<glm::vec3> path(glm::vec3 from, glm::vec3 to, std::vector<glm::vec3> const& crates = {}) const;
    // Nothing between the eyes of somebody there and the chest of somebody else.
    bool sees(glm::vec3 feet, glm::vec3 other) const;
    // The best place, within the blocks [low, high) of that storey, to hold an
    // angle on `watched`: in sight of it, from afar, behind something or back to a
    // wall, and never close to one of `taken`. `way`, of a door: from its side, not
    // facing it.
    std::optional<glm::vec3> angle_on(Doorway const& watched, glm::ivec2 low, glm::ivec2 high, int storey, std::vector<glm::vec3> const& taken) const;
    // On the door of that room nearest to `from`, or the next one.
    std::optional<Post> post_in(Room const& room, glm::vec3 from, std::vector<glm::vec3> const& taken) const;
    // Takes out what the blocks that went since the last call were holding.
    // What is hard always holds, and beams.
    std::vector<Block> take_loose();

    // The chunks changed since the last call: y * kChunksX + x, then the
    // storeys one after the other.
    std::vector<int> take_changed();
    // The blocks of a chunk, in as few boxes as a simple merge gives.
    std::vector<Box> boxes(int chunk) const;
    // What is left of the details that hold to a chunk.
    std::vector<Detail> details(int chunk) const;

private:
    // Of the stairs, seen from above: up to the landing, the landing, from it
    // to the next storey.
    enum class Part : std::uint8_t { None, Up, Landing, Over };
    static bool inside(glm::ivec3 block);
    static std::size_t index(glm::ivec3 block);
    static std::size_t chunk_of(glm::ivec3 block);
    Part part_at(glm::ivec2 block) const;
    // Of the flight that leaves from `storey`, at a point over stairs.
    float stairs_height(glm::vec2 point, int storey) const;
    void add_stairs(Stairs const& stairs);
    // Boards, beams and a trapdoor under the rooms that have a light floor.
    void lay_floors(std::uint32_t seed);
    // Into _by_chunk.
    void sort_details();

    std::vector<Material> _blocks;
    // Taken out since take_loose.
    std::vector<glm::ivec3> _gone;
    // What each took from bullets.
    std::vector<std::uint8_t> _worn;
    std::vector<std::uint8_t> _finish;
    // How many blocks each place of each floor has below kWalkHeight; none for
    // those of the stairs.
    std::vector<std::uint8_t> _in_the_way;
    // Holes left by trapdoors, in the floor of each storey.
    std::vector<bool> _open;
    std::vector<Part> _parts;
    std::vector<Stairs> _stairs;
    std::vector<bool> _covered;
    int _storeys = kMaxStoreys;
    std::vector<Room> _rooms;
    std::vector<Place> _targets;
    std::vector<Door> _doors;
    std::vector<glm::ivec3> _crates;
    std::vector<glm::ivec3> _trapdoors;
    std::vector<Detail> _details;
    std::array<std::vector<std::uint32_t>, static_cast<std::size_t>(kChunks)> _by_chunk;
    int _entrance = 0;
    std::array<bool, static_cast<std::size_t>(kChunks)> _changed{};
};

}
