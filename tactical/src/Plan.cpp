// What a seed makes: the rooms along their corridor, what each is for, and
// its furniture.
#include "Decor.hpp"
#include <algorithm>
#include <random>

namespace tactical {

namespace {

constexpr std::size_t kMaxTargets = 12;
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
Shape pillar() { return { Piece::None, { 2, 2 }, { { { 0, 0, 0 }, { 2, 2, kBlocks.z }, Material::Hard } } }; }
Shape crate() { return { Piece::None, { 4, 4 }, {}, true }; }

struct Builder {
    Building& building;
    std::mt19937& random;
    // Apart: which walls are reinforced changes nothing else of a seed.
    std::mt19937 steel;
    std::vector<Building::Room>& rooms;
    std::vector<glm::ivec2>& crates;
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

    int below(int count) { return static_cast<int>(random() % static_cast<std::uint32_t>(count)); }
    static std::size_t spot(glm::ivec2 at) { return static_cast<std::size_t>(at.y * kBlocks.x + at.x); }
    static glm::ivec3 block(bool along_x, int line, int i, int z)
    {
        return along_x ? glm::ivec3{ i, line * kCell, z } : glm::ivec3{ line * kCell, i, z };
    }

    // What breaks in a wall: all of it, nothing, some of its cells, or what is
    // above a hard base, as high as the windows' sills.
    enum class WallKind { Soft, Hard, Panels, Base };
    // Wall `line` (in cells), over the cells [from, to) along it, its ends
    // hard: that is where walls meet.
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
        // One light cell in four, all its height.
        std::vector<bool> reinforced(hard.size());
        for (std::size_t cell = 0; cell < reinforced.size(); ++cell)
            reinforced[cell] = steel() % 4 == 0;
        for (int i = from * kCell; i <= to * kCell; ++i) {
            bool const end = i == from * kCell || i == to * kCell;
            for (int z = 0; z < kBlocks.z; ++z) {
                bool const held = end || hard[static_cast<std::size_t>(i / kCell - from)] || (kind == WallKind::Base && z < kWindowFrom);
                building.set(block(along_x, line, i, z), held ? Material::Hard
                    : reinforced[static_cast<std::size_t>(i / kCell - from)] ? Material::Reinforced : Material::Soft);
            }
        }
    }
    void open(bool along_x, int line, int cell, int bottom)
    {
        for (int i = kDoorFrom; i <= kDoorTo; ++i)
            for (int z = bottom; z < kDoorHeight; ++z)
                building.set(block(along_x, line, cell * kCell + i, z), Material::None);
        openings.push_back({ along_x, line, cell, bottom });
        if (bottom == 0)
            doors.push_back({ glm::ivec2(block(along_x, line, cell * kCell + kCell / 2, 0)), along_x });
    }
    WallKind inner_wall()
    {
        switch (below(6)) {
            case 0: return WallKind::Hard;
            case 1: return WallKind::Soft;
            case 2: return WallKind::Base;
            default: return WallKind::Panels;
        }
    }

    void add_room(int axis, int from, int to, int a, int b, RoomKind kind)
    {
        Building::Room room;
        room.low[axis] = from;
        room.high[axis] = to;
        room.low[1 - axis] = std::min(a, b);
        room.high[1 - axis] = std::max(a, b);
        room.kind = kind;
        rooms.push_back(room);
    }

    // Along the main corridor, on one side of it.
    struct Slot {
        int from, to;
        enum { Rooms, Long, Passage } kind = Rooms;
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
        wall(along_x, near, slot.from, slot.to, inner_wall());
        int const door = slot.from + below(width);
        open(along_x, near, door, 0);
        for (int cell = slot.from; cell < slot.to; ++cell)
            if (cell != door && below(4) == 0)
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

    // The rooms on one side of the corridor, and the passages between them
    // to the outside wall. With a hall, gives the cell of the way in.
    int side(int axis, int near, int far, bool with_hall)
    {
        int const length = axis == 0 ? kCellsX : kCellsY;
        int const low = std::min(near, far);
        int const high = std::max(near, far);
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

        for (Slot const& one : slots)
            if (one.to < length)
                wall(axis != 0, one.to, low, high, inner_wall());
        std::vector<std::size_t> halls;
        for (std::size_t i = 0; i < slots.size(); ++i)
            if (slots[i].kind == Slot::Rooms)
                halls.push_back(i);
        std::size_t const hall = with_hall ? halls[static_cast<std::size_t>(below(static_cast<int>(halls.size())))] : slots.size();

        for (std::size_t i = 0; i < slots.size(); ++i) {
            Slot const& one = slots[i];
            if (one.kind == Slot::Passage) {
                add_room(axis, one.from, one.to, near, far, RoomKind::Corridor);
                // Nothing stands where it meets the main one.
                doors.push_back({ glm::ivec2(block(axis == 0, near, one.from * kCell + kCell / 2, 0)), axis == 0 });
                // Another way in, or some light.
                open(axis == 0, far, one.from, below(2) == 0 ? 0 : kWindowFrom);
                continue;
            }
            std::vector<int> passages;
            if (i > 0 && slots[i - 1].kind == Slot::Passage)
                passages.push_back(one.from);
            if (i + 1 < slots.size() && slots[i + 1].kind == Slot::Passage)
                passages.push_back(one.to);
            slot(axis, one, near, far, i == hall, passages);
            // From one to the next without the corridor.
            if (i + 1 < slots.size() && slots[i + 1].kind != Slot::Passage && below(2) == 0)
                open(axis != 0, one.to, low + below(high - low), 0);
        }
        return with_hall ? slots[hall].from + below(slots[hall].to - slots[hall].from) : -1;
    }

    void give_kinds()
    {
        std::array<int, kRoomKinds> given{};
        for (Building::Room& room : rooms) {
            // Long ones are for either.
            if (room.kind == RoomKind::Archive && below(2) == 0)
                room.kind = RoomKind::Lockers;
            if (room.kind != RoomKind::Office)
                continue;
            glm::ivec2 const size = room.high - room.low;
            int const cells = size.x * size.y;
            using enum RoomKind;
            std::vector<RoomKind> const fit = cells <= 12 ? std::vector{ Restroom, Storage, Servers, Office, Kitchen }
                : cells <= 20 ? std::vector{ Kitchen, Meeting, Office, Lounge, Storage, Servers }
                             : std::vector{ OpenSpace, Lounge, Meeting, Kitchen, Storage };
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

    // Where one stands in a room: 3 x 3 blocks free.
    bool stands(glm::ivec2 at) const
    {
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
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
    // would close a passage.
    bool put(Building::Room const& room, Shape const& shape, glm::ivec2 corner, int turn, bool on_wall)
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
        // Not in front of a window, when it hides it.
        if (on_wall && height > kWindowFrom)
            for (int x = 0; x < shape.size.x; ++x)
                if (building.at({ place(x, -1), kWindowFrom + 1 }) == Material::None)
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
            crates.push_back(corner);
        for (Part const& part : shape.parts)
            for (int z = 0; z < part.size.z; ++z)
                for (int y = 0; y < part.size.y; ++y)
                    for (int x = 0; x < part.size.x; ++x)
                        building.set({ place(part.low.x + x, part.low.y + y), part.low.z + z }, part.material);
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
            count -= put(room, shape, corner, turn, on_wall);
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
                add(room, low_table(), cells / 12, kFree);
                add(room, screen(), cells / 10, kFree);
                break;
            case RoomKind::Corridor:
                add(room, cabinet(), 1 + cells / 8, kOnWall);
                add(room, bench(), 1 + cells / 8, kOnWall);
                add(room, locker(), 1 + cells / 12, kOnWall);
                // To go along it from one to the next.
                if (std::min(size.x, size.y) >= kCorridorWidth)
                    add(room, screen(), cells / 7, kFree);
                break;
            case RoomKind::Office:
                add(room, desk(), std::max(1, cells / 5), kOnWall);
                add(room, bookcase(), 1 + cells / 10, kOnWall);
                add(room, cabinet(), 1 + cells / 10, kOnWall);
                add(room, screen(), cells / 8, kFree);
                break;
            case RoomKind::OpenSpace:
                add(room, twin_desk(), cells / 4, kFree);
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
                add(room, table(), cells / 5, kFree);
                break;
            case RoomKind::Lounge:
                add(room, sofa(), 1 + cells / 7, kOnWall);
                add(room, low_table(), 1 + cells / 12, kFree);
                add(room, sofa(), cells / 12, kFree);
                add(room, bookcase(), 1 + cells / 10, kOnWall);
                add(room, screen(), cells / 12, kFree);
                break;
            case RoomKind::Storage:
                add(room, rack(), 1 + cells / 6, kOnWall);
                add(room, crate(), 1 + cells / 8, kFree);
                add(room, rack(), 1 + cells / 6, kFree);
                break;
            case RoomKind::Servers:
                add(room, servers(9), 1 + cells / 5, kFree);
                add(room, servers(6), 1, kOnWall);
                add(room, locker(), 1 + cells / 10, kOnWall);
                break;
            case RoomKind::Restroom:
                add(room, stalls(cells > 8 ? 4 : 3), 1, kOnWall);
                add(room, basins(), 1 + cells / 10, kOnWall);
                break;
            case RoomKind::Archive:
                add(room, rack(), 1 + cells / 4, kOnWall);
                add(room, rack(), cells / 4, kFree);
                add(room, table(), 1, kFree);
                break;
            case RoomKind::Lockers:
                add(room, locker(), 2 + cells / 3, kOnWall);
                add(room, bench(), cells / 4, kFree);
                add(room, basins(), 1, kOnWall);
                break;
        }
    }

    void keep_doors_clear()
    {
        for (glm::ivec2 at{ 0, 0 }; at.y < kBlocks.y; ++at.y)
            for (at.x = 0; at.x < kBlocks.x; ++at.x)
                blocked[spot(at)] = building.at({ at, 0 }) != Material::None;
        for (Door const& door : doors)
            for (int away = -4; away <= 4; ++away)
                for (int i = -2; i <= 2; ++i) {
                    glm::ivec2 const at = door.middle + (door.along_x ? glm::ivec2{ i, away } : glm::ivec2{ away, i });
                    if (at.x >= 0 && at.y >= 0 && at.x < kBlocks.x && at.y < kBlocks.y)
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
            if (away.x + away.y < 30)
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
                while (steps < 12 && building.at({ at + kWays[way] * (steps + 1), 5 }) == Material::None)
                    ++steps;
                return steps;
            };
            for (int i = 0; i < 8 && open_to(turn) < 8; ++i)
                turn = (turn + 3) % 8;
            return Building::Place{ at, turn };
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
    }
    return "";
}

Building::Building(std::uint32_t seed) : Building()
{
    // Its output is set by the standard, unlike the distributions'.
    std::mt19937 random(seed);
    Builder builder{ .building = *this, .random = random, .steel = std::mt19937(seed ^ 0x57ee1u), .rooms = _rooms, .crates = _crates, .details = _details, .doors = {}, .openings = {} };

    // Around: hard, with windows and a few panels to blow up.
    for (bool const along_x : { true, false }) {
        int const cells = along_x ? kCellsX : kCellsY;
        for (int const line : { 0, along_x ? kCellsY : kCellsX }) {
            for (int cell = 0; cell < cells; ++cell) {
                int const kind = builder.below(6);
                using WallKind = Builder::WallKind;
                builder.wall(along_x, line, cell, cell + 1, kind == 0 ? WallKind::Soft : kind == 2 ? WallKind::Base : WallKind::Hard);
                if (kind == 1)
                    builder.open(along_x, line, cell, kWindowFrom);
            }
        }
    }

    // A corridor from one side to the other, rooms on both sides. It starts
    // at the way in, or a hall leads to it.
    int const axis = builder.below(2);
    Room corridor;
    corridor.kind = RoomKind::Corridor;
    int const across = axis == 0 ? kCellsY : kCellsX;
    int const line = (across - kCorridorWidth) / 2 - 1 + builder.below(3);
    corridor.low[axis] = 0;
    corridor.high[axis] = axis == 0 ? kCellsX : kCellsY;
    corridor.low[1 - axis] = line;
    corridor.high[1 - axis] = line + kCorridorWidth;
    builder.side(axis, line, 0, false);
    int const way_in = builder.side(axis, line + kCorridorWidth, across, axis == 0);
    _entrance = axis == 0 ? way_in : line + builder.below(kCorridorWidth);
    int const back = line + builder.below(kCorridorWidth);
    builder.open(axis != 0, axis == 0 ? builder.below(2) * kCellsX : 0, back, 0);
    builder.open(true, kCellsY, _entrance, 0);
    _rooms.push_back(corridor);

    builder.give_kinds();
    builder.keep_doors_clear();
    for (Room const& room : _rooms)
        builder.furnish(room);

    // One in each, in no order.
    std::vector<Room> order = _rooms;
    for (std::size_t i = order.size(); i > 1; --i)
        std::swap(order[i - 1], order[static_cast<std::size_t>(builder.below(static_cast<int>(i)))]);
    for (Room const& room : order)
        if (_targets.size() < kMaxTargets)
            if (auto const place = builder.stand_in(room, { _entrance * kCell + kCell / 2, kBlocks.y - 1 }))
                _targets.push_back(*place);
    dress_walls(_details, *this, builder.openings, seed);
    sort_details();
    _changed.fill(true);
}

Building::Room const *Building::room_at(glm::vec3 position) const
{
    glm::vec3 const in = (position - block_corner({ 0, 0, 0 })) / (kBlock * static_cast<float>(kCell));
    glm::ivec2 const cell(glm::floor(glm::vec2(in)));
    for (Room const& room : _rooms)
        if (cell.x >= room.low.x && cell.y >= room.low.y && cell.x < room.high.x && cell.y < room.high.y)
            return &room;
    return nullptr;
}

}
