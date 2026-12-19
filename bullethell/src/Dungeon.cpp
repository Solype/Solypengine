#include "Dungeon.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>

namespace bullethell {

namespace {

constexpr int kMaxRooms = 9;
constexpr int kRoomAttempts = 80;
constexpr int kMinRoomSide = 3;
constexpr int kMaxRoomSide = 5;

struct Room {
    int x, y, width, height;

    int center_x() const { return x + width / 2; }
    int center_y() const { return y + height / 2; }
    // With at least one cell of wall between the two.
    bool apart_from(Room const& other) const
    {
        return x > other.x + other.width || other.x > x + width
            || y > other.y + other.height || other.y > y + height;
    }
};

}

DungeonLayout generate_dungeon(std::uint32_t seed)
{
    // Its output is set by the standard, unlike the distributions'.
    std::mt19937 random(seed);
    auto below = [&random](int count) {
        return static_cast<int>(random() % static_cast<std::uint32_t>(count));
    };

    DungeonLayout layout;
    layout.floor.assign(static_cast<std::size_t>(kDungeonSize * kDungeonSize), 0);
    auto dig = [&layout](int x, int y) { layout.floor[static_cast<std::size_t>(y * kDungeonSize + x)] = 1; };
    auto dig_row = [&dig](int from, int to, int y) {
        for (int x = std::min(from, to); x <= std::max(from, to); ++x)
            dig(x, y);
    };
    auto dig_column = [&dig](int x, int from, int to) {
        for (int y = std::min(from, to); y <= std::max(from, to); ++y)
            dig(x, y);
    };

    std::vector<Room> rooms;
    for (int attempt = 0; attempt < kRoomAttempts && rooms.size() < kMaxRooms; ++attempt) {
        // One per line: the order they're drawn in is part of the result.
        Room room {};
        room.width = kMinRoomSide + below(kMaxRoomSide - kMinRoomSide + 1);
        room.height = kMinRoomSide + below(kMaxRoomSide - kMinRoomSide + 1);
        // Off the sides of the grid, which stay walls.
        room.x = 1 + below(kDungeonSize - room.width - 1);
        room.y = 1 + below(kDungeonSize - room.height - 1);
        if (!std::all_of(rooms.begin(), rooms.end(), [&room](Room const& other) { return room.apart_from(other); }))
            continue;

        for (int y = room.y; y < room.y + room.height; ++y)
            dig_row(room.x, room.x + room.width - 1, y);

        if (rooms.empty()) {
            // The entrance, the only opening to the outside.
            dig_column(kDungeonSize / 2, 0, room.center_y());
            dig_row(kDungeonSize / 2, room.center_x(), room.center_y());
        } else {
            // A corridor to the nearest room already there.
            auto const distance = [&room](Room const& other) {
                return std::abs(room.center_x() - other.center_x()) + std::abs(room.center_y() - other.center_y());
            };
            Room const& to = *std::min_element(rooms.begin(), rooms.end(),
                [&distance](Room const& a, Room const& b) { return distance(a) < distance(b); });
            if (below(2) == 0) {
                dig_row(room.center_x(), to.center_x(), room.center_y());
                dig_column(to.center_x(), room.center_y(), to.center_y());
            } else {
                dig_column(room.center_x(), room.center_y(), to.center_y());
                dig_row(room.center_x(), to.center_x(), to.center_y());
            }
        }
        rooms.push_back(room);
    }

    // Walls: the cells around the floor, put together in blocks as big as
    // possible (one entity and one collider each).
    std::vector<std::uint8_t> wall(layout.floor.size(), 0);
    auto wall_at = [&wall](int x, int y) -> std::uint8_t& {
        return wall[static_cast<std::size_t>(y * kDungeonSize + x)];
    };
    for (int y = 0; y < kDungeonSize; ++y)
        for (int x = 0; x < kDungeonSize; ++x)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (!layout.is_floor(x, y) && layout.is_floor(x + dx, y + dy))
                        wall_at(x, y) = 1;

    for (int y = 0; y < kDungeonSize; ++y) {
        for (int x = 0; x < kDungeonSize; ++x) {
            if (!wall_at(x, y))
                continue;
            DungeonWall block { x, y, 1, 1 };
            while (x + block.width < kDungeonSize && wall_at(x + block.width, y))
                ++block.width;
            auto full_row = [&](int row) {
                for (int i = x; i < x + block.width; ++i)
                    if (!wall_at(i, row))
                        return false;
                return true;
            };
            while (y + block.height < kDungeonSize && full_row(y + block.height))
                ++block.height;
            for (int row = y; row < y + block.height; ++row)
                for (int i = x; i < x + block.width; ++i)
                    wall_at(i, row) = 0;
            layout.walls.push_back(block);
        }
    }
    return layout;
}

std::uint32_t random_dungeon_seed()
{
    return std::max<std::uint32_t>(std::random_device {}(), 1);
}

std::vector<components3d::CuboidChunk> dungeon_wall_chunks(DungeonLayout const& layout, float height,
    renderer::Color color)
{
    constexpr int kSquares = (kDungeonSize + kDungeonChunkCells - 1) / kDungeonChunkCells;
    std::vector<components3d::CuboidChunk> squares(static_cast<std::size_t>(kSquares * kSquares));
    for (DungeonWall const& wall : layout.walls) {
        glm::vec2 const from = dungeon_corner(wall.x, wall.y);
        glm::vec2 const to = dungeon_corner(wall.x + wall.width, wall.y + wall.height);
        components3d::CuboidChunk::Box box;
        box.position = { (from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f, 0.0f };
        box.size = { to.x - from.x, height, from.y - to.y };
        box.color = color;
        box.specular = 0.2f;
        squares[static_cast<std::size_t>(wall.y / kDungeonChunkCells * kSquares + wall.x / kDungeonChunkCells)].add(box);
    }
    std::vector<components3d::CuboidChunk> chunks;
    for (components3d::CuboidChunk& square : squares)
        if (!square.boxes().empty())
            chunks.push_back(std::move(square));
    return chunks;
}

bool inside_dungeon(glm::vec2 position)
{
    glm::vec2 const first = dungeon_corner(0, 0);
    glm::vec2 const last = dungeon_corner(kDungeonSize, kDungeonSize);
    return position.x >= first.x && position.x <= last.x && position.y <= first.y && position.y >= last.y;
}

bool blocked_by_dungeon(DungeonLayout const& layout, glm::vec2 position, float margin)
{
    if (layout.floor.empty())
        return false;
    glm::vec2 const first = dungeon_corner(0, 0);
    for (float const dx : { -margin, margin }) {
        for (float const dy : { -margin, margin }) {
            glm::vec2 const corner { position.x + dx, position.y + dy };
            if (inside_dungeon(corner)
                && !layout.is_floor(static_cast<int>(std::floor((corner.x - first.x) / kDungeonCell)),
                    static_cast<int>(std::floor((first.y - corner.y) / kDungeonCell))))
                return true;
        }
    }
    return false;
}

}
