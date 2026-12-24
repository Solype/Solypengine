// What a seed makes: the rooms along their corridor, what each is for, and
// its furniture.
#include "Decor.hpp"
#include <algorithm>
#include <random>

namespace tactical {

namespace {

// On each storey.
constexpr int kTargets = 5;
// The main corridor, in cells. Those that cross it are one wide.
constexpr int kCorridorWidth = 2;

// A piece of furniture, its back at y = 0, in blocks.
struct Part {
    glm::ivec3 low, size;
    Material material;
};
struct Shape {
    Piece piece;
    glm::ivec2 size;
    std::vector<Part> parts;
    // Pushed around instead of made of blocks.
    bool crate = false;
};

constexpr Material kWood = Material::Wood;
constexpr Material kFabric = Material::Fabric;
constexpr Material kMetal = Material::Metal;
constexpr Material kCeramic = Material::Ceramic;

// One block is 25 cm: a seat is 2 high, a table 3, a counter 4.
Shape desk()
{
    return { Piece::Desk, { 6, 6 }, { { { 0, 0, 0 }, { 1, 3, 2 }, kWood }, { { 5, 0, 0 }, { 1, 3, 2 }, kWood }, { { 0, 0, 2 }, { 6, 3, 1 }, kWood },
        { { 2, 0, 3 }, { 2, 1, 1 }, kMetal }, { { 2, 4, 0 }, { 2, 2, 2 }, kFabric }, { { 2, 5, 2 }, { 2, 1, 2 }, kFabric } } };
}
// Two people face to face, a screen between them.
Shape twin_desk()
{
    return { Piece::TwinDesk, { 6, 11 }, { { { 0, 5, 0 }, { 6, 1, 5 }, kFabric }, { { 0, 2, 2 }, { 6, 3, 1 }, kWood }, { { 0, 6, 2 }, { 6, 3, 1 }, kWood },
        { { 0, 2, 0 }, { 1, 3, 2 }, kWood }, { { 5, 2, 0 }, { 1, 3, 2 }, kWood }, { { 0, 6, 0 }, { 1, 3, 2 }, kWood },
        { { 5, 6, 0 }, { 1, 3, 2 }, kWood }, { { 2, 4, 3 }, { 2, 1, 1 }, kMetal }, { { 2, 6, 3 }, { 2, 1, 1 }, kMetal },
        { { 2, 0, 0 }, { 2, 1, 4 }, kFabric }, { { 2, 1, 0 }, { 2, 1, 2 }, kFabric }, { { 2, 10, 0 }, { 2, 1, 4 }, kFabric },
        { { 2, 9, 0 }, { 2, 1, 2 }, kFabric } } };
}
Shape bookcase() { return { Piece::Bookcase, { 6, 1 }, { { { 0, 0, 0 }, { 6, 1, 8 }, kWood } } }; }
Shape cabinet() { return { Piece::Cabinet, { 4, 2 }, { { { 0, 0, 0 }, { 4, 2, 4 }, kMetal } } }; }
Shape locker() { return { Piece::Locker, { 4, 2 }, { { { 0, 0, 0 }, { 4, 2, 7 }, kMetal } } }; }
Shape bench() { return { Piece::Bench, { 6, 2 }, { { { 0, 0, 0 }, { 6, 2, 2 }, kWood } } }; }
Shape board() { return { Piece::Board, { 6, 1 }, { { { 0, 0, 3 }, { 6, 1, 4 }, kCeramic } } }; }
// Metal uprights, boxes on wooden boards: one sees between them.
Shape rack()
{
    return { Piece::Rack, { 8, 2 }, { { { 0, 0, 0 }, { 1, 2, 8 }, kMetal }, { { 7, 0, 0 }, { 1, 2, 8 }, kMetal }, { { 1, 0, 2 }, { 6, 2, 1 }, kWood },
        { { 1, 0, 5 }, { 6, 2, 1 }, kWood }, { { 1, 0, 0 }, { 2, 2, 2 }, kFabric }, { { 4, 0, 3 }, { 2, 2, 1 }, kFabric },
        { { 2, 0, 6 }, { 3, 2, 1 }, kFabric } } };
}
Shape meeting_table(int length)
{
    Shape shape{ Piece::MeetingTable, { length, 8 }, { { { 1, 3, 0 }, { 1, 2, 2 }, kWood }, { { length - 2, 3, 0 }, { 1, 2, 2 }, kWood },
        { { 0, 2, 2 }, { length, 4, 1 }, kWood } } };
    for (int x = 1; x + 2 <= length; x += 3)
        for (int const y : { 0, 7 })
            shape.parts.push_back({ { x, y, 0 }, { 2, 1, 3 }, kFabric });
    return shape;
}
Shape table() { return { Piece::Table, { 4, 4 }, { { { 1, 1, 0 }, { 2, 2, 2 }, kWood }, { { 0, 0, 2 }, { 4, 4, 1 }, kWood } } }; }
Shape counter()
{
    return { Piece::Counter, { 9, 2 }, { { { 0, 0, 0 }, { 9, 2, 3 }, kWood }, { { 0, 0, 3 }, { 3, 2, 1 }, kCeramic }, { { 3, 0, 3 }, { 3, 2, 1 }, kMetal },
        { { 6, 0, 3 }, { 3, 2, 1 }, kCeramic } } };
}
Shape fridge() { return { Piece::Fridge, { 3, 3 }, { { { 0, 0, 0 }, { 3, 3, 7 }, kMetal } } }; }
Shape island() { return { Piece::Island, { 8, 3 }, { { { 0, 0, 0 }, { 8, 3, 3 }, kWood }, { { 0, 0, 3 }, { 8, 3, 1 }, kCeramic } } }; }
Shape sofa()
{
    return { Piece::Sofa, { 8, 3 }, { { { 0, 0, 0 }, { 8, 1, 4 }, kFabric }, { { 0, 1, 0 }, { 1, 2, 3 }, kFabric }, { { 7, 1, 0 }, { 1, 2, 3 }, kFabric },
        { { 1, 1, 0 }, { 6, 2, 2 }, kFabric } } };
}
Shape low_table() { return { Piece::LowTable, { 4, 2 }, { { { 0, 0, 0 }, { 4, 2, 1 }, kWood } } }; }
Shape stalls(int count)
{
    Shape shape{ Piece::Stalls, { count * 4 + 1, 5 }, {} };
    for (int i = 0; i <= count; ++i)
        shape.parts.push_back({ { i * 4, 0, 0 }, { 1, 5, 7 }, kWood });
    for (int i = 0; i < count; ++i)
        shape.parts.push_back({ { i * 4 + 1, 0, 0 }, { 3, 2, 2 }, kCeramic });
    return shape;
}
Shape basins() { return { Piece::Basins, { 6, 2 }, { { { 0, 0, 0 }, { 6, 2, 3 }, kCeramic } } }; }
Shape servers(int length) { return { Piece::Servers, { length, 3 }, { { { 0, 0, 0 }, { length, 3, 8 }, kMetal } } }; }
Shape reception()
{
    return { Piece::Reception, { 10, 4 }, { { { 0, 3, 0 }, { 10, 1, 4 }, kWood }, { { 0, 0, 0 }, { 1, 3, 4 }, kWood }, { { 4, 2, 2 }, { 3, 1, 1 }, kWood },
        { { 5, 2, 3 }, { 1, 1, 1 }, kMetal } } };
}
// Between two people who'd rather not see each other: one hides behind it,
// crouched or not quite upright.
Shape screen() { return { Piece::Screen, { 7, 1 }, { { { 0, 0, 0 }, { 7, 1, 6 }, kFabric } } }; }
Shape pillar() { return { Piece::None, { 2, 2 }, { { { 0, 0, 0 }, { 2, 2, kStorey - 1 }, Material::Hard } } }; }
Shape crate() { return { Piece::None, { 4, 4 }, {}, true }; }

struct Builder {
    Building& building;
    std::mt19937& random;
    // Counts the walls with something light: one in five is brick, which bullets
    // break; a charge opens the others.
    std::uint32_t light_walls;
    // Apart: the looks change nothing else of a seed.
    std::mt19937 paint;
    std::vector<Building::Room>& rooms;
    std::vector<glm::ivec3>& crates;
    std::vector<Detail>& details;
    struct Door {
        glm::ivec2 middle;
        bool along_x;
    };
    std::vector<Door> doors;
    std::vector<Opening> openings;
    // Where nobody stands, and where nothing may be put.
    std::vector<bool> blocked = std::vector<bool>(static_cast<std::size_t>(kBlocks.x * kBlocks.y), false);
    std::vector<bool> reserved = blocked;
    // The storey under way, and the look most of its walls have.
    int storey = 0;
    std::uint8_t finish = 0;

    void start(int which)
    {
        storey = which;
        finish = static_cast<std::uint8_t>(paint() % 4u);
        doors.clear();
        openings.clear();
        blocked.assign(blocked.size(), false);
        reserved = blocked;
        for (Building::Stairs const& stairs : building.stairs())
            for (glm::ivec2 at = stairs.low; at.y < stairs.high.y; ++at.y)
                for (at.x = stairs.low.x; at.x < stairs.high.x; ++at.x)
                    blocked[spot(at)] = true;
    }
    // Of the storey: `at.z` from its floor.
    glm::ivec3 up(glm::ivec3 at) const { return at + glm::ivec3{ 0, 0, storey * kStorey }; }
    Material material_at(glm::ivec3 at) const { return building.at(up(at)); }
    int below(int count) { return static_cast<int>(random() % static_cast<std::uint32_t>(count)); }
    static std::size_t spot(glm::ivec2 at) { return static_cast<std::size_t>(at.y * kBlocks.x + at.x); }
    static glm::ivec3 block(bool along_x, int line, int i, int z)
    {
        return along_x ? glm::ivec3{ i, line * kCell, z } : glm::ivec3{ line * kCell, i, z };
    }

    // What breaks in a wall: all of it, nothing, some of its cells, or what is
    // above a hard base, as high as the windows' sills.
    enum class WallKind { Soft, Hard, Panels, Base };
    // Wall `line` (in cells), over the cells [from, to) along it.
    void wall(bool along_x, int line, int from, int to, WallKind kind)
    {
        // Panels: one or two cells of each in turn.
        std::vector<bool> hard(static_cast<std::size_t>(to - from), kind == WallKind::Hard);
        if (kind == WallKind::Panels) {
            bool now = below(2) == 0;
            for (std::size_t cell = 0; cell < hard.size(); ++cell) {
                hard[cell] = now;
                bool const twice = cell > 0 && hard[cell - 1] == now;
                // The second is never as the first: there is always some of each.
                if (cell == 0 || twice || below(2) == 0)
                    now = !now;
            }
        }
        // All of what is light in it, one wall in four.
        Material const light = kind != WallKind::Hard && light_walls++ % 5u == 0 ? Material::Soft : Material::Reinforced;
        build(along_x, line, from, hard, kind == WallKind::Base, light, paint() % 3u != 0 ? finish : static_cast<std::uint8_t>(paint() % 4u));
    }
    // Its ends hard: that is where walls meet.
    void build(bool along_x, int line, int from, std::vector<bool> const& hard, bool base, Material light, std::uint8_t look)
    {
        int const to = from + static_cast<int>(hard.size());
        for (int i = from * kCell; i <= to * kCell; ++i) {
            bool const end = i == from * kCell || i == to * kCell;
            for (int z = 0; z < kStorey; ++z) {
                bool const held = end || hard[static_cast<std::size_t>(i / kCell - from)] || (base && z < kWindowFrom);
                building.set(up(block(along_x, line, i, z)), held ? Material::Hard : light, look);
            }
        }
    }

    // The walls around, as an architect draws them: one look for the whole
    // building, its windows one over the other.
    struct Facade {
        bool brick = false; // over a hard base; or hard, with light bays
        int every = 4;      // a cell in that many has a window
        std::uint8_t look = 0;
        std::vector<Opening> ways;          // on the ground floor; windows above
        std::vector<glm::ivec4> blind;      // cells [x, z) by [y, w), no window: stairs
    };
    void around(Facade const& facade)
    {
        for (bool const along_x : { true, false }) {
            int const lines = along_x ? kCellsY : kCellsX;
            int const cells = along_x ? kCellsX : kCellsY;
            auto const sides = [along_x](int line, int cell) {
                return along_x ? std::pair{ glm::ivec2{ cell, line - 1 }, glm::ivec2{ cell, line } } : std::pair{ glm::ivec2{ line - 1, cell }, glm::ivec2{ line, cell } };
            };
            for (int line = 0; line <= lines; ++line)
                for (int from = 0; from < cells;) {
                    int to = from;
                    while (to < cells && building.covers(sides(line, to).first) != building.covers(sides(line, to).second))
                        ++to;
                    if (to == from) {
                        ++from;
                        continue;
                    }
                    auto const window = [&](int cell) {
                        for (glm::ivec4 const& blind : facade.blind)
                            for (glm::ivec2 const at : { sides(line, cell).first, sides(line, cell).second })
                                if (building.covers(at) && at.x >= blind.x && at.y >= blind.y && at.x < blind.z && at.y < blind.w)
                                    return false;
                        return (cell + line) % facade.every == 0;
                    };
                    std::vector<bool> hard;
                    for (int cell = from; cell < to; ++cell)
                        hard.push_back(!facade.brick && window(cell));
                    build(along_x, line, from, hard, facade.brick, Material::Reinforced, facade.look);
                    for (int cell = from; cell < to; ++cell) {
                        bool const way = std::ranges::any_of(facade.ways, [&](Opening const& one) { return one.along_x == along_x && one.line == line && one.cell == cell; });
                        if (way && storey == 0)
                            open(along_x, line, cell, 0);
                        else if (window(cell))
                            open(along_x, line, cell, kWindowFrom);
                    }
                    from = to;
                }
        }
    }
    // Over the storey, all but the way of the stairs.
    void slab(bool last)
    {
        for (int y = 0; y < kBlocks.y; ++y)
            for (int x = 0; x < kBlocks.x; ++x) {
                bool const inside = building.covers({ x / kCell, y / kCell }) || building.covers({ (x - 1) / kCell, y / kCell })
                    || building.covers({ x / kCell, (y - 1) / kCell }) || building.covers({ (x - 1) / kCell, (y - 1) / kCell });
                bool const open = !last && std::ranges::any_of(building.stairs(), [&](Building::Stairs const& stairs) {
                    return x >= stairs.low.x && y >= stairs.low.y && x < stairs.high.x && y < stairs.high.y;
                });
                if (inside && !open)
                    building.set(up({ x, y, kStorey - 1 }), Material::Hard);
            }
    }
    // The flights up from here; from the last storey, what keeps one from
    // falling into those below.
    void climb(Building::Stairs const& stairs, bool last)
    {
        int const across = 1 - stairs.along;
        int const width = stairs.high[across] - stairs.low[across];
        for (int row = 0; row < Building::kFlight + Building::kLanding; ++row)
            for (int column = 0; column < width; ++column) {
                glm::ivec2 at;
                at[stairs.along] = stairs.way > 0 ? stairs.low[stairs.along] + row : stairs.high[stairs.along] - 1 - row;
                at[across] = stairs.low[across] + column;
                auto const fill = [&](int from, int to, Material material) {
                    for (int z = from; z < to; ++z)
                        building.set(up({ at, z }), material, finish);
                };
                bool const middle = column == Building::kFlightWidth;
                if (last) {
                    if (row < Building::kFlight && (middle || (row == 0 && column < Building::kFlightWidth)))
                        fill(0, kWindowFrom, Material::Hard);
                } else if (row >= Building::kFlight) {
                    fill(kStorey / 2 - 1, kStorey / 2, Material::Stairs);
                } else if (middle) {
                    fill(0, kStorey, Material::Hard);
                } else if (column < Building::kFlightWidth) {
                    int const top = row / 2;
                    fill(storey == 0 ? 0 : top - 2, top, Material::Stairs);
                } else {
                    int const top = kStorey - (row + 2) / 2;
                    fill(top - 2, top, Material::Stairs);
                    // Nobody goes under them.
                    if (storey == 0 && row == 0)
                        fill(0, top - 2, Material::Hard);
                }
            }
        if (!last)
            dress_stairs(details, stairs, storey);
    }
    void open(bool along_x, int line, int cell, int bottom)
    {
        for (int i = kDoorFrom; i <= kDoorTo; ++i)
            for (int z = bottom; z < kDoorHeight; ++z)
                building.set(up(block(along_x, line, cell * kCell + i, z)), Material::None);
        openings.push_back({ along_x, line, cell, bottom });
    }
    WallKind inner_wall()
    {
        switch (below(8)) {
            case 0: return WallKind::Hard;
            case 1: return WallKind::Base;
            case 2:
            case 3: return WallKind::Panels;
            default: return WallKind::Soft;
        }
    }
    // Of this storey, or none.
    int room_of(glm::ivec2 cell) const
    {
        for (std::size_t i = 0; i < rooms.size(); ++i)
            if (rooms[i].storey == storey && glm::all(glm::greaterThanEqual(cell, rooms[i].low)) && glm::all(glm::lessThan(cell, rooms[i].high)))
                return static_cast<int>(i);
        return -1;
    }
    // Keeps the doors it takes to go everywhere from the way in, and closes the
    // others: with a barricade, or for good. One window in two has one too.
    void close_doors(int entrance)
    {
        for (std::size_t i = openings.size(); i > 1; --i)
            std::swap(openings[i - 1], openings[static_cast<std::size_t>(below(static_cast<int>(i)))]);
        // The rooms one goes between have the same number; no wall between corridors.
        std::vector<int> group(rooms.size());
        for (std::size_t i = 0; i < rooms.size(); ++i)
            group[i] = rooms[i].kind == RoomKind::Corridor ? -1 : static_cast<int>(i);
        std::erase_if(openings, [&](Opening& one) {
            if (one.bottom > 0) {
                one.barricaded = below(2) == 0;
                return false;
            }
            glm::ivec2 const cell = one.along_x ? glm::ivec2{ one.cell, one.line } : glm::ivec2{ one.line, one.cell };
            int const a = room_of(cell);
            int const b = room_of(cell - (one.along_x ? glm::ivec2{ 0, 1 } : glm::ivec2{ 1, 0 }));
            if (a < 0 || b < 0) {
                one.barricaded = !(one.along_x && one.line == kCellsY && one.cell == entrance);
                return false;
            }
            int const from = group[static_cast<std::size_t>(a)];
            int const to = group[static_cast<std::size_t>(b)];
            if (from != to) {
                std::ranges::replace(group, from, to);
                return false;
            }
            one.barricaded = below(3) != 0;
            if (!one.barricaded)
                // As the wall beside it.
                for (int i = kDoorFrom; i <= kDoorTo; ++i)
                    for (int z = 0; z < kDoorHeight; ++z) {
                        glm::ivec3 const like = up(block(one.along_x, one.line, one.cell * kCell + kDoorFrom - 1, z));
                        building.set(up(block(one.along_x, one.line, one.cell * kCell + i, z)), building.at(like), building.finish_at(like));
                    }
            return !one.barricaded;
        });
        for (Opening const& one : openings)
            if (one.bottom == 0)
                doors.push_back({ glm::ivec2(block(one.along_x, one.line, one.cell * kCell + kCell / 2, 0)), one.along_x });
    }
    // Once the rest is in place: nothing hangs on them.
    void barricade()
    {
        for (Opening const& one : openings)
            for (int i = kDoorFrom; i <= kDoorTo && one.barricaded; ++i)
                for (int z = one.bottom; z < kDoorHeight; ++z)
                    building.set(up(block(one.along_x, one.line, one.cell * kCell + i, z)), Material::Barricade, barricade_finish(one.along_x));
    }

    void add_room(int axis, int from, int to, int a, int b, RoomKind kind)
    {
        Building::Room room;
        room.low[axis] = from;
        room.high[axis] = to;
        room.low[1 - axis] = std::min(a, b);
        room.high[1 - axis] = std::max(a, b);
        room.kind = kind;
        room.storey = storey;
        rooms.push_back(room);
    }

    // Along the main corridor, on one side of it.
    struct Slot {
        int from, to;
        // A yard is outside: the building goes around it.
        enum { Rooms, Long, Passage, Stairs, Yard } kind = Rooms;
    };

    // [from, to) without a passage: big rooms, and maybe a long narrow one.
    void fill(std::vector<Slot>& slots, int from, int to)
    {
        if (to - from >= 7 && below(3) != 0) {
            if (below(2) == 0) {
                slots.push_back({ from, from + 2, Slot::Long });
                from += 2;
            } else {
                to -= 2;
                fill_rooms(slots, from, to);
                slots.push_back({ to, to + 2, Slot::Long });
                return;
            }
        }
        fill_rooms(slots, from, to);
    }
    void fill_rooms(std::vector<Slot>& slots, int from, int to)
    {
        int const width = to - from;
        if (width >= 8) {
            int const middle = from + width / 2 + (width % 2 != 0 ? below(2) : 0);
            slots.push_back({ from, middle });
            slots.push_back({ middle, to });
        } else {
            slots.push_back({ from, to });
        }
    }

    // A room, or one behind another, against the corridor at `near`.
    // `passages`: the lines of its sides that a passage goes along.
    void slot(int axis, Slot const& slot, int near, int far, bool hall, std::vector<int> const& passages)
    {
        bool const along_x = axis == 0;
        int const side = far > near ? 1 : -1;
        int const depth = std::abs(far - near);
        int const width = slot.to - slot.from;
        wall(along_x, near, slot.from, slot.to, slot.kind == Slot::Stairs ? WallKind::Hard : inner_wall());
        if (slot.kind == Slot::Stairs) {
            open(along_x, near, slot.from + below(width), 0);
            add_room(axis, slot.from, slot.to, near, far, RoomKind::Stairs);
            return;
        }
        int const door = slot.from + below(width);
        open(along_x, near, door, 0);
        for (int cell = slot.from; cell < slot.to; ++cell)
            if (cell != door && below(12) == 0)
                open(along_x, near, cell, kWindowFrom);

        bool const deep = slot.kind == Slot::Rooms && !hall && depth >= 5 && (depth >= 7 || below(3) == 0);
        int const behind = near + side * (deep ? 2 + below(depth - 4) : 0);
        // From the passages, into the room at the back.
        for (int const line : passages) {
            int const cell = std::min(behind, far) + below(std::abs(far - behind));
            if (deep || below(2) == 0)
                open(!along_x, line, cell, 0);
        }
        if (!deep) {
            add_room(axis, slot.from, slot.to, near, far, hall ? RoomKind::Hall : slot.kind == Slot::Long ? RoomKind::Archive : RoomKind::Office);
            return;
        }
        wall(along_x, behind, slot.from, slot.to, inner_wall());
        // Always a way in, whatever the passages.
        if (passages.empty() || below(2) == 0)
            open(along_x, behind, slot.from + below(width), 0);
        add_room(axis, slot.from, slot.to, near, behind, RoomKind::Office);
        add_room(axis, slot.from, slot.to, behind, far, RoomKind::Office);
    }

    // The rooms on one side of the corridor, and the passages between them to
    // the outside wall: the same on every storey.
    struct Wing {
        int axis, near, far;
        std::vector<Slot> slots;
        std::size_t hall; // which one, or none
    };
    Wing lay_out(int axis, int near, int far, bool with_hall)
    {
        int const length = axis == 0 ? kCellsX : kCellsY;
        std::vector<Slot> slots;
        int from = 0;
        auto const passage = [&](int at) {
            fill(slots, from, at);
            slots.push_back({ at, at + 1, Slot::Passage });
            from = at + 1;
        };
        if (length >= 17 && below(2) == 0) {
            int const first = 5 + below(2);
            passage(first);
            passage(first + 6);
        } else {
            passage(4 + below(length - 8));
        }
        fill(slots, from, length);

        // The stairs, beside the largest room.
        std::size_t widest = 0;
        for (std::size_t i = 1; i < slots.size(); ++i)
            if (slots[i].kind == Slot::Rooms && (slots[widest].kind != Slot::Rooms || slots[i].to - slots[i].from > slots[widest].to - slots[widest].from))
                widest = i;
        Slot stairs = slots[widest];
        stairs.kind = Slot::Stairs;
        bool const before = below(2) == 0;
        if (before)
            slots[widest].from = stairs.to = stairs.from + 2;
        else
            slots[widest].to = stairs.from = stairs.to - 2;
        if (slots[widest].to - slots[widest].from <= 2)
            slots[widest].kind = Slot::Long;
        slots.insert(slots.begin() + static_cast<std::ptrdiff_t>(widest + (before ? 0 : 1)), stairs);

        std::vector<std::size_t> large;
        for (std::size_t i = 0; i < slots.size(); ++i)
            if (slots[i].kind == Slot::Rooms)
                large.push_back(i);
        std::size_t const hall = with_hall && !large.empty() ? large[static_cast<std::size_t>(below(static_cast<int>(large.size())))] : slots.size();
        return { axis, near, far, std::move(slots), hall };
    }
    // One of its large rooms left out: the building is an L, a T or a U.
    // False: none can be.
    bool cut(Wing& wing)
    {
        std::vector<std::size_t> large;
        for (std::size_t i = 0; i < wing.slots.size(); ++i)
            if (wing.slots[i].kind == Slot::Rooms && i != wing.hall)
                large.push_back(i);
        if (large.empty())
            return false;
        wing.slots[large[static_cast<std::size_t>(below(static_cast<int>(large.size())))]].kind = Slot::Yard;
        return true;
    }

    void side(Wing const& wing)
    {
        auto const& [axis, near, far, slots, hall] = wing;
        int const length = axis == 0 ? kCellsX : kCellsY;
        int const low = std::min(near, far);
        int const high = std::max(near, far);
        auto const is = [&](std::size_t i, auto kind) { return i < slots.size() && slots[i].kind == kind; };
        for (std::size_t i = 0; i < slots.size(); ++i)
            // Next to a yard, it is the wall around.
            if (slots[i].to < length && !is(i, Slot::Yard) && !is(i + 1, Slot::Yard))
                wall(axis != 0, slots[i].to, low, high, is(i, Slot::Stairs) || is(i + 1, Slot::Stairs) ? WallKind::Hard : inner_wall());

        for (std::size_t i = 0; i < slots.size(); ++i) {
            Slot const& one = slots[i];
            if (one.kind == Slot::Yard)
                continue;
            if (one.kind == Slot::Passage) {
                add_room(axis, one.from, one.to, near, far, RoomKind::Corridor);
                // Nothing stands where it meets the main one.
                doors.push_back({ glm::ivec2(block(axis == 0, near, one.from * kCell + kCell / 2, 0)), axis == 0 });
                continue;
            }
            std::vector<int> passages;
            if (i > 0 && is(i - 1, Slot::Passage))
                passages.push_back(one.from);
            if (is(i + 1, Slot::Passage))
                passages.push_back(one.to);
            slot(axis, one, near, far, i == hall && storey == 0, passages);
            // From one to the next without the corridor.
            auto const joins = [&](std::size_t k) { return is(k, Slot::Rooms) || is(k, Slot::Long); };
            if (joins(i) && joins(i + 1) && below(2) == 0)
                open(axis != 0, one.to, low + below(high - low), 0);
        }
    }

    void give_kinds()
    {
        std::array<int, kRoomKinds> given{};
        for (Building::Room& room : rooms) {
            if (room.storey != storey)
                continue;
            // Long ones are for either.
            if (room.kind == RoomKind::Archive && below(2) == 0)
                room.kind = RoomKind::Lockers;
            if (room.kind != RoomKind::Office)
                continue;
            glm::ivec2 const size = room.high - room.low;
            int const cells = size.x * size.y;
            using enum RoomKind;
            // People come in and eat on the ground floor, and work above.
            std::vector<RoomKind> const fit = storey == 0
                ? (cells <= 12 ? std::vector{ Restroom, Storage, Office, Kitchen }
                    : cells <= 20 ? std::vector{ Kitchen, Lounge, Storage, Meeting }
                                  : std::vector{ Lounge, Kitchen, Meeting, Storage })
                : (cells <= 12 ? std::vector{ Restroom, Office, Servers, Storage }
                    : cells <= 20 ? std::vector{ Office, Meeting, Servers, Lounge }
                                  : std::vector{ OpenSpace, Meeting, OpenSpace, Lounge });
            // The one there are the fewest of.
            std::size_t const first = static_cast<std::size_t>(below(static_cast<int>(fit.size())));
            RoomKind best = fit[first];
            for (std::size_t i = 1; i < fit.size(); ++i) {
                RoomKind const other = fit[(first + i) % fit.size()];
                if (given[static_cast<std::size_t>(other)] < given[static_cast<std::size_t>(best)])
                    best = other;
            }
            room.kind = best;
            ++given[static_cast<std::size_t>(best)];
        }
    }

    // Where one goes at ease in a room: 5 x 5 blocks free, twice as wide as a player.
    bool stands(glm::ivec2 at) const
    {
        for (int y = -2; y <= 2; ++y)
            for (int x = -2; x <= 2; ++x)
                if (blocked[spot(at + glm::ivec2{ x, y })])
                    return false;
        return true;
    }
    static glm::ivec2 inner_low(Building::Room const& room) { return room.low * kCell + 1; }
    static glm::ivec2 inner_high(Building::Room const& room) { return room.high * kCell; }
    // All of it is still linked: no corner one can't go to.
    bool linked(Building::Room const& room) const
    {
        glm::ivec2 const low = inner_low(room) + 1;
        glm::ivec2 const high = inner_high(room) - 1;
        std::vector<glm::ivec2> free;
        std::vector<bool> left(blocked.size(), false);
        for (int y = low.y; y < high.y; ++y)
            for (int x = low.x; x < high.x; ++x)
                if (stands({ x, y })) {
                    free.push_back({ x, y });
                    left[spot({ x, y })] = true;
                }
        if (free.empty())
            return false;
        std::vector<glm::ivec2> to_visit{ free.front() };
        left[spot(free.front())] = false;
        std::size_t seen = 0;
        while (!to_visit.empty()) {
            glm::ivec2 const at = to_visit.back();
            to_visit.pop_back();
            ++seen;
            for (glm::ivec2 const way : { glm::ivec2{ 1, 0 }, glm::ivec2{ -1, 0 }, glm::ivec2{ 0, 1 }, glm::ivec2{ 0, -1 } })
                if (left[spot(at + way)]) {
                    left[spot(at + way)] = false;
                    to_visit.push_back(at + way);
                }
        }
        return seen == free.size();
    }

    // Puts it there, turned by quarters, unless something is in the way or it
    // would close a passage. `around`: how many blocks one keeps to go around it.
    bool put(Building::Room const& room, Shape const& shape, glm::ivec2 corner, int turn, bool on_wall, int around = 0)
    {
        glm::ivec2 const size = turn % 2 == 0 ? shape.size : glm::ivec2{ shape.size.y, shape.size.x };
        glm::ivec2 const low = inner_low(room);
        glm::ivec2 const high = inner_high(room);
        if (corner.x < low.x || corner.y < low.y || corner.x + size.x > high.x || corner.y + size.y > high.y)
            return false;
        auto const place = [&](int x, int y) -> glm::ivec2 {
            switch (turn) {
                case 0: return corner + glm::ivec2{ x, y };
                case 1: return corner + glm::ivec2{ y, shape.size.x - 1 - x };
                case 2: return corner + glm::ivec2{ shape.size.x - 1 - x, shape.size.y - 1 - y };
                default: return corner + glm::ivec2{ shape.size.y - 1 - y, x };
            }
        };
        int height = 0;
        for (Part const& part : shape.parts)
            height = std::max(height, part.low.z + part.size.z);
        for (int y = 0; y < size.y; ++y)
            for (int x = 0; x < size.x; ++x)
                if (blocked[spot(corner + glm::ivec2{ x, y })] || reserved[spot(corner + glm::ivec2{ x, y })])
                    return false;
        for (int y = -around; y < size.y + around; ++y)
            for (int x = -around; x < size.x + around; ++x)
                if (glm::ivec2 const at = corner + glm::ivec2{ x, y }; at.x < low.x || at.y < low.y || at.x >= high.x || at.y >= high.y || blocked[spot(at)])
                    return false;
        // Not in front of a window, when it hides it.
        if (on_wall && height > kWindowFrom)
            for (int x = 0; x < shape.size.x; ++x)
                if (material_at({ place(x, -1), kWindowFrom + 1 }) == Material::None)
                    return false;

        std::vector<glm::ivec2> taken;
        auto const take = [&](glm::ivec2 at) {
            if (!blocked[spot(at)]) {
                blocked[spot(at)] = true;
                taken.push_back(at);
            }
        };
        if (shape.crate)
            for (int y = 0; y < size.y; ++y)
                for (int x = 0; x < size.x; ++x)
                    take(corner + glm::ivec2{ x, y });
        for (Part const& part : shape.parts)
            for (int y = 0; y < part.size.y; ++y)
                for (int x = 0; x < part.size.x; ++x)
                    take(place(part.low.x + x, part.low.y + y));
        if (!linked(room)) {
            for (glm::ivec2 const at : taken)
                blocked[spot(at)] = false;
            return false;
        }
        if (shape.crate)
            crates.push_back({ corner, storey });
        for (Part const& part : shape.parts)
            for (int z = 0; z < part.size.z; ++z)
                for (int y = 0; y < part.size.y; ++y)
                    for (int x = 0; x < part.size.x; ++x)
                        building.set(up({ place(part.low.x + x, part.low.y + y), part.low.z + z }), part.material);
        dress(details, shape.piece, shape.size, corner, turn);
        return true;
    }

    // Its back to a wall, or away from them. As many as asked, if they fit.
    void add(Building::Room const& room, Shape const& shape, int count, bool on_wall)
    {
        int const most_tries = count * 10;
        for (int tries = 0; tries < 20 + most_tries && count > 0; ++tries) {
            int const turn = below(4);
            glm::ivec2 const size = turn % 2 == 0 ? shape.size : glm::ivec2{ shape.size.y, shape.size.x };
            glm::ivec2 const low = inner_low(room);
            glm::ivec2 const most = inner_high(room) - size;
            if (most.x < low.x || most.y < low.y)
                continue;
            glm::ivec2 corner;
            corner.x = low.x + below(most.x - low.x + 1);
            corner.y = low.y + below(most.y - low.y + 1);
            if (on_wall) {
                int const axis = turn % 2 == 0 ? 1 : 0;
                corner[axis] = turn < 2 ? low[axis] : most[axis];
            }
            // Closer to the rest only where there is no better place.
            count -= put(room, shape, corner, turn, on_wall, on_wall ? 0 : tries < 10 + most_tries / 2 ? 5 : 3);
        }
    }

    void furnish(Building::Room const& room)
    {
        glm::ivec2 const size = room.high - room.low;
        int const cells = size.x * size.y;
        constexpr bool kOnWall = true;
        constexpr bool kFree = false;
        // What holds the ceiling of a big one.
        if (cells >= 20) {
            int const along = size.x >= size.y ? 0 : 1;
            for (int third = 1; third <= 2; ++third) {
                glm::ivec2 corner = (room.low + room.high) * kCell / 2;
                corner[along] = room.low[along] * kCell + size[along] * kCell * third / 3;
                put(room, pillar(), corner, 0, kFree);
            }
        }
        switch (room.kind) {
            case RoomKind::Hall:
                add(room, reception(), 1, kFree);
                add(room, sofa(), 1 + cells / 12, kOnWall);
                add(room, bench(), 2, kOnWall);
                add(room, low_table(), cells / 16, kFree);
                add(room, screen(), cells / 14, kFree);
                break;
            case RoomKind::Corridor:
                add(room, cabinet(), 1 + cells / 14, kOnWall);
                add(room, bench(), 1 + cells / 14, kOnWall);
                add(room, locker(), cells / 12, kOnWall);
                // To go along it from one to the next.
                if (std::min(size.x, size.y) >= kCorridorWidth)
                    add(room, screen(), cells / 12, kFree);
                break;
            case RoomKind::Office:
                add(room, desk(), std::max(1, cells / 7), kOnWall);
                add(room, bookcase(), 1 + cells / 10, kOnWall);
                add(room, cabinet(), 1 + cells / 10, kOnWall);
                add(room, screen(), cells / 12, kFree);
                break;
            case RoomKind::OpenSpace:
                add(room, twin_desk(), cells / 6, kFree);
                add(room, cabinet(), 1 + cells / 10, kOnWall);
                add(room, bookcase(), 1 + cells / 12, kOnWall);
                add(room, screen(), cells / 10, kFree);
                break;
            case RoomKind::Meeting:
                add(room, meeting_table(std::max(size.x, size.y) >= 5 ? 16 : 10), 1 + cells / 28, kFree);
                add(room, board(), 1, kOnWall);
                add(room, cabinet(), 1 + cells / 12, kOnWall);
                add(room, sofa(), cells / 16, kOnWall);
                add(room, screen(), cells / 14, kFree);
                break;
            case RoomKind::Kitchen:
                add(room, counter(), 1 + cells / 14, kOnWall);
                add(room, fridge(), 1 + cells / 16, kOnWall);
                add(room, island(), 1, kFree);
                add(room, table(), cells / 8, kFree);
                break;
            case RoomKind::Lounge:
                add(room, sofa(), 1 + cells / 10, kOnWall);
                add(room, low_table(), 1 + cells / 12, kFree);
                add(room, sofa(), cells / 16, kFree);
                add(room, bookcase(), 1 + cells / 10, kOnWall);
                add(room, screen(), cells / 12, kFree);
                break;
            case RoomKind::Storage:
                add(room, rack(), 1 + cells / 8, kOnWall);
                add(room, crate(), 1 + cells / 12, kFree);
                add(room, rack(), cells / 8, kFree);
                break;
            case RoomKind::Servers:
                add(room, servers(9), 1 + cells / 8, kFree);
                add(room, servers(6), 1, kOnWall);
                add(room, locker(), 1 + cells / 10, kOnWall);
                break;
            case RoomKind::Restroom:
                add(room, stalls(cells > 8 ? 4 : 3), 1, kOnWall);
                add(room, basins(), 1 + cells / 10, kOnWall);
                break;
            case RoomKind::Archive:
                add(room, rack(), 1 + cells / 6, kOnWall);
                add(room, rack(), cells / 8, kFree);
                add(room, table(), 1, kFree);
                break;
            case RoomKind::Lockers:
                add(room, locker(), 2 + cells / 5, kOnWall);
                add(room, bench(), cells / 8, kFree);
                add(room, basins(), 1, kOnWall);
                break;
            case RoomKind::Stairs:
                add(room, bench(), 1 + cells / 12, kOnWall);
                add(room, locker(), cells / 12, kOnWall);
                break;
        }
    }

    void keep_doors_clear()
    {
        for (glm::ivec2 at{ 0, 0 }; at.y < kBlocks.y; ++at.y)
            for (at.x = 0; at.x < kBlocks.x; ++at.x)
                blocked[spot(at)] = blocked[spot(at)] || material_at({ at, 0 }) != Material::None;
        for (Door const& door : doors)
            for (int away = -4; away <= 4; ++away)
                for (int i = -2; i <= 2; ++i) {
                    glm::ivec2 const at = door.middle + (door.along_x ? glm::ivec2{ i, away } : glm::ivec2{ away, i });
                    if (at.x >= 0 && at.y >= 0 && at.x < kBlocks.x && at.y < kBlocks.y)
                        reserved[spot(at)] = true;
                }
        // At the foot of the stairs.
        for (Building::Stairs const& stairs : building.stairs())
            for (int row = 1; row <= 5; ++row)
                for (int i = stairs.low[1 - stairs.along]; i < stairs.high[1 - stairs.along]; ++i) {
                    glm::ivec2 at;
                    at[stairs.along] = stairs.way > 0 ? stairs.low[stairs.along] - row : stairs.high[stairs.along] - 1 + row;
                    at[1 - stairs.along] = i;
                    reserved[spot(at)] = true;
                }
    }

    // Somewhere to stand in it, with some room around, looking at more than
    // the wall in front.
    std::optional<Building::Place> stand_in(Building::Room const& room, glm::ivec2 entrance)
    {
        glm::ivec2 const low = inner_low(room) + 2;
        glm::ivec2 const size = inner_high(room) - 2 - low;
        for (int tries = 0; tries < 60; ++tries) {
            glm::ivec2 at;
            at.x = low.x + below(size.x);
            at.y = low.y + below(size.y);
            glm::ivec2 const away = glm::abs(at - entrance);
            // Not right behind the way in.
            if (storey == 0 && away.x + away.y < 30)
                continue;
            bool free = true;
            for (int y = -2; y <= 2; ++y)
                for (int x = -2; x <= 2; ++x)
                    free = free && !blocked[spot(at + glm::ivec2{ x, y })];
            if (!free)
                continue;
            constexpr glm::ivec2 kWays[8] = { { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 } };
            int turn = below(8);
            auto const open_to = [&](int way) {
                int steps = 0;
                while (steps < 12 && material_at({ at + kWays[way] * (steps + 1), 5 }) == Material::None)
                    ++steps;
                return steps;
            };
            for (int i = 0; i < 8 && open_to(turn) < 8; ++i)
                turn = (turn + 3) % 8;
            return Building::Place{ at, turn, storey };
        }
        return std::nullopt;
    }
};

}

char const *name_of(RoomKind kind)
{
    switch (kind) {
        case RoomKind::Hall: return "Accueil";
        case RoomKind::Corridor: return "Couloir";
        case RoomKind::Office: return "Bureau";
        case RoomKind::OpenSpace: return "Open space";
        case RoomKind::Meeting: return "Salle de réunion";
        case RoomKind::Kitchen: return "Cuisine";
        case RoomKind::Lounge: return "Salon";
        case RoomKind::Storage: return "Réserve";
        case RoomKind::Servers: return "Salle serveurs";
        case RoomKind::Restroom: return "Sanitaires";
        case RoomKind::Archive: return "Archives";
        case RoomKind::Lockers: return "Vestiaires";
        case RoomKind::Stairs: return "Escalier";
    }
    return "";
}

Building::Building(std::uint32_t seed) : Building()
{
    // Its output is set by the standard, unlike the distributions'.
    std::mt19937 random(seed);
    Builder builder{ .building = *this, .random = random, .light_walls = seed, .paint = std::mt19937(seed ^ 0xc0105u), .rooms = _rooms, .crates = _crates, .details = _details, .doors = {}, .openings = {} };
    using Slot = Builder::Slot;

    // A corridor from one side to the other, rooms on both sides. It starts
    // at the way in, or a hall leads to it.
    int const axis = builder.below(2);
    _storeys = 2 + builder.below(kMaxStoreys - 1);
    int const length = axis == 0 ? kCellsX : kCellsY;
    int const across = axis == 0 ? kCellsY : kCellsX;
    int const line = (across - kCorridorWidth) / 2 - 1 + builder.below(3);
    std::array<Builder::Wing, 2> wings{ builder.lay_out(axis, line, 0, false), builder.lay_out(axis, line + kCorridorWidth, across, axis == 0) };
    bool const first = builder.below(3) != 0 && builder.cut(wings[0]);
    if (!first || builder.below(3) == 0)
        builder.cut(wings[1]);

    Builder::Facade facade;
    facade.brick = builder.paint() % 2u == 0;
    facade.every = 4 + static_cast<int>(builder.paint() % 2u);
    facade.look = static_cast<std::uint8_t>(builder.paint() % 4u);
    _covered.assign(static_cast<std::size_t>(kCellsX * kCellsY), true);
    for (Builder::Wing const& wing : wings) {
        int const low = std::min(wing.near, wing.far);
        int const high = std::max(wing.near, wing.far);
        for (Slot const& slot : wing.slots) {
            glm::ivec2 from, to;
            from[axis] = slot.from;
            to[axis] = slot.to;
            from[1 - axis] = low;
            to[1 - axis] = high;
            if (slot.kind == Slot::Yard)
                for (int y = from.y; y < to.y; ++y)
                    for (int x = from.x; x < to.x; ++x)
                        _covered[static_cast<std::size_t>(y * kCellsX + x)] = false;
            // Another way in.
            if (slot.kind == Slot::Passage && builder.below(2) == 0)
                facade.ways.push_back({ axis == 0, wing.far, slot.from, 0 });
            if (slot.kind == Slot::Stairs) {
                facade.blind.push_back({ from, to });
                // Against the outside wall, what is left before them a lobby.
                Stairs stairs{ .low = from * kCell + 1, .high = to * kCell, .along = 1 - axis, .way = wing.far > wing.near ? 1 : -1 };
                if (stairs.way > 0)
                    stairs.low[stairs.along] = stairs.high[stairs.along] - kFlight - kLanding;
                else
                    stairs.high[stairs.along] = stairs.low[stairs.along] + kFlight + kLanding;
                add_stairs(stairs);
            }
        }
    }
    if (axis == 0) {
        Slot const& hall = wings[1].slots[wings[1].hall < wings[1].slots.size() ? wings[1].hall : 0];
        _entrance = hall.from + builder.below(hall.to - hall.from);
    } else {
        _entrance = line + builder.below(kCorridorWidth);
    }
    facade.ways.push_back({ true, kCellsY, _entrance, 0 });
    facade.ways.push_back({ axis != 0, axis == 0 ? builder.below(2) * kCellsX : 0, line + builder.below(kCorridorWidth), 0 });

    for (int storey = 0; storey < _storeys; ++storey) {
        bool const last = storey == _storeys - 1;
        std::size_t const seen = _details.size();
        builder.start(storey);
        builder.around(facade);
        for (Builder::Wing const& wing : wings)
            builder.side(wing);
        builder.add_room(axis, 0, length, line, line + kCorridorWidth, RoomKind::Corridor);
        builder.slab(last);
        builder.close_doors(_entrance);

        builder.give_kinds();
        builder.keep_doors_clear();
        std::vector<Room> order;
        for (Room const& room : _rooms)
            if (room.storey == storey)
                order.push_back(room);
        for (Room const& room : order)
            builder.furnish(room);

        // One in each, in no order.
        for (std::size_t i = order.size(); i > 1; --i)
            std::swap(order[i - 1], order[static_cast<std::size_t>(builder.below(static_cast<int>(i)))]);
        int left = kTargets;
        for (Room const& room : order)
            if (left > 0 && room.kind != RoomKind::Stairs)
                if (auto const place = builder.stand_in(room, { _entrance * kCell + kCell / 2, kBlocks.y - 1 })) {
                    _targets.push_back(*place);
                    --left;
                }
        dress_walls(_details, *this, builder.openings, storey, seed);
        builder.barricade();
        for (Opening const& one : builder.openings)
            if (one.bottom == 0)
                _doors.push_back({ glm::ivec2(Builder::block(one.along_x, one.line, one.cell * kCell + kCell / 2, 0)), one.along_x, storey, one.barricaded });
        // Made from the floor up.
        for (std::size_t i = seen; i < _details.size(); ++i) {
            Detail& detail = _details[i];
            detail.low.z += static_cast<float>(storey) * kStoreyHeight;
            detail.high.z += static_cast<float>(storey) * kStoreyHeight;
            if (detail.whole) {
                detail.held.z += storey * kStorey;
                if (detail.held_to.x >= 0)
                    detail.held_to.z += storey * kStorey;
            }
        }
        for (Stairs const& stairs : _stairs)
            builder.climb(stairs, last);
    }
    lay_floors(seed);
    dress_floors(_details, *this);
    sort_details();
    _changed.fill(true);
    _gone.clear();
}

void Building::lay_floors(std::uint32_t seed)
{
    // Apart: it changes nothing else of a seed.
    std::mt19937 random(seed ^ 0xf1002u);
    constexpr int kPeriod = kBetweenBeams + 1;
    for (Room const& room : _rooms) {
        if (room.storey == 0 || !light_floor(room.kind))
            continue;
        int const z = room.storey * kStorey - 1;
        glm::ivec2 const low = room.low * kCell + 1;
        glm::ivec2 const high = room.high * kCell;
        // Beams go the short way.
        int const across = high.x - low.x >= high.y - low.y ? 0 : 1;
        for (int y = low.y; y < high.y; ++y)
            for (int x = low.x; x < high.x; ++x) {
                glm::ivec3 const block{ x, y, z };
                // Under a wall or a pillar, or over one, it stays hard.
                auto const wall = [this](glm::ivec3 other) { return at(other) != Material::None && !furniture(at(other)); };
                if (at(block) == Material::Hard && !wall(block + glm::ivec3{ 0, 0, 1 }) && !wall(block - glm::ivec3{ 0, 0, 1 }))
                    set(block, (block[across] - low[across]) % kPeriod == kBetweenBeams ? Material::Beam : Material::Floor);
            }

        // A trapdoor, between two beams, with nothing over nor under it.
        std::vector<glm::ivec2> places;
        for (int y = low.y + 1; y + kTrapdoor < high.y; ++y)
            for (int x = low.x + 1; x + kTrapdoor < high.x; ++x) {
                if ((glm::ivec2{ x, y }[across] - low[across]) % kPeriod != 0)
                    continue;
                bool fits = true;
                for (int j = -1; j <= kTrapdoor && fits; ++j)
                    for (int i = -1; i <= kTrapdoor && fits; ++i)
                        fits = (at({ x + i, y + j, z }) == Material::Floor || at({ x + i, y + j, z }) == Material::Beam)
                            && _in_the_way[index({ x + i, y + j, room.storey })] == 0 && _in_the_way[index({ x + i, y + j, room.storey - 1 })] == 0;
                for (glm::ivec3 const crate : _crates)
                    fits = fits && ((crate.z != room.storey && crate.z != room.storey - 1) || crate.x + 4 < x || crate.y + 4 < y || crate.x > x + kTrapdoor || crate.y > y + kTrapdoor);
                if (fits)
                    places.push_back({ x, y });
            }
        if (places.empty())
            continue;
        glm::ivec2 const place = places[random() % places.size()];
        for (int j = -1; j <= kTrapdoor; ++j)
            for (int i = -1; i <= kTrapdoor; ++i)
                set({ place.x + i, place.y + j, z }, i < 0 || j < 0 || i == kTrapdoor || j == kTrapdoor ? Material::Beam : Material::Hatch);
        _trapdoors.push_back({ place, room.storey });
    }
}

Building::Room const *Building::room_at(glm::vec3 position) const
{
    glm::vec3 const in = (position - block_corner({ 0, 0, 0 })) / (kBlock * static_cast<float>(kCell));
    glm::ivec2 const cell(glm::floor(glm::vec2(in)));
    int const storey = spot_of(position).z;
    for (Room const& room : _rooms)
        if (room.storey == storey && cell.x >= room.low.x && cell.y >= room.low.y && cell.x < room.high.x && cell.y < room.high.y)
            return &room;
    return nullptr;
}

}
