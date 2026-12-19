// Headless tests of the dungeon generator. Run with `./build.sh test` or
// ctest; takes no argument.
#include "Dungeon.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

using namespace bullethell;

namespace {

int g_failures = 0;

#define CHECK(condition, seed)                                                                   \
    do {                                                                                         \
        if (!(condition)) {                                                                      \
            ++g_failures;                                                                        \
            std::printf("  FAILED %s:%d: %s (seed %u)\n", __FILE__, __LINE__, #condition, seed); \
        }                                                                                        \
    } while (0)

// FNV-1a of the whole layout.
std::uint32_t checksum(DungeonLayout const& layout)
{
    std::uint32_t hash = 2166136261u;
    auto add = [&hash](int value) { hash = (hash ^ static_cast<std::uint32_t>(value)) * 16777619u; };
    for (std::uint8_t const cell : layout.floor)
        add(cell);
    for (DungeonWall const& wall : layout.walls)
        for (int const value : { wall.x, wall.y, wall.width, wall.height })
            add(value);
    return hash;
}

void print(DungeonLayout const& layout)
{
    for (int y = 0; y < kDungeonSize; ++y) {
        for (int x = 0; x < kDungeonSize; ++x)
            std::printf("%s", layout.is_floor(x, y) ? ". " : "# ");
        std::printf("\n");
    }
}

void check_layout(std::uint32_t seed)
{
    DungeonLayout const layout = generate_dungeon(seed);
    CHECK(checksum(layout) == checksum(generate_dungeon(seed)), seed);

    // All of the floor, walking from the entrance.
    std::vector<std::uint8_t> reached(layout.floor.size(), 0);
    std::vector<std::pair<int, int>> todo { { kDungeonSize / 2, 0 } };
    CHECK(layout.is_floor(kDungeonSize / 2, 0), seed);
    while (!todo.empty()) {
        auto const [x, y] = todo.back();
        todo.pop_back();
        if (!layout.is_floor(x, y) || reached[static_cast<std::size_t>(y * kDungeonSize + x)])
            continue;
        reached[static_cast<std::size_t>(y * kDungeonSize + x)] = 1;
        for (auto const& [dx, dy] : { std::pair { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } })
            todo.emplace_back(x + dx, y + dy);
    }
    CHECK(reached == layout.floor, seed);

    // Walls: never on the floor nor on each other, and all around the
    // floor but at the entrance.
    std::vector<int> walls(layout.floor.size(), 0);
    for (DungeonWall const& wall : layout.walls)
        for (int y = wall.y; y < wall.y + wall.height; ++y)
            for (int x = wall.x; x < wall.x + wall.width; ++x)
                ++walls[static_cast<std::size_t>(y * kDungeonSize + x)];
    for (int y = 0; y < kDungeonSize; ++y) {
        for (int x = 0; x < kDungeonSize; ++x) {
            int const count = walls[static_cast<std::size_t>(y * kDungeonSize + x)];
            CHECK(count <= (layout.is_floor(x, y) ? 0 : 1), seed);
            if (!layout.is_floor(x, y))
                continue;
            bool const on_side = x == 0 || y == 0 || x == kDungeonSize - 1 || y == kDungeonSize - 1;
            CHECK(!on_side || (x == kDungeonSize / 2 && y == 0), seed);
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (!on_side && !layout.is_floor(x + dx, y + dy))
                        CHECK(walls[static_cast<std::size_t>((y + dy) * kDungeonSize + x + dx)] == 1, seed);
        }
    }

    // The same cells, in the world.
    for (int y = 0; y < kDungeonSize; ++y)
        for (int x = 0; x < kDungeonSize; ++x) {
            glm::vec2 const middle = (dungeon_corner(x, y) + dungeon_corner(x + 1, y + 1)) * 0.5f;
            CHECK(blocked_by_dungeon(layout, middle, 10.0f) == !layout.is_floor(x, y), seed);
        }
    CHECK(!blocked_by_dungeon(layout, { 0.0f, 0.0f }, 10.0f), seed);

    // Drawn by chunks: every wall once, each inside its chunk's bounds.
    std::size_t boxes = 0;
    for (components3d::CuboidChunk const& chunk : dungeon_wall_chunks(layout, 40.0f, renderer::Color::White)) {
        CHECK(!chunk.boxes().empty(), seed);
        boxes += chunk.boxes().size();
        for (components3d::CuboidChunk::Box const& box : chunk.boxes()) {
            glm::vec3 const half { box.size.x * 0.5f, box.size.z * 0.5f, 0.0f };
            CHECK(glm::all(glm::greaterThanEqual(box.position - half, chunk.low() - 1e-3f)), seed);
            CHECK(glm::all(glm::lessThanEqual(box.position + half + glm::vec3(0.0f, 0.0f, box.size.y),
                chunk.high() + 1e-3f)), seed);
        }
    }
    CHECK(boxes == layout.walls.size(), seed);
}

}

int main(int argc, char** argv)
{
    if (argc > 1 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0)) {
        std::printf("Usage: %s\n\nTests the dungeon generator, prints the dungeon of seed 1. No option, no\n"
                    "environment variable. Example: ./build-tests/bullethell/dungeon_tests\n", argv[0]);
        return 0;
    }
    for (std::uint32_t seed = 1; seed <= 2000; ++seed)
        check_layout(seed);

    print(generate_dungeon(1));
    // Fixed: a compiler or a library for which it changes would give its
    // players other walls than the server's. Changed the generator on
    // purpose? Put the new value here.
    std::uint32_t const sum = checksum(generate_dungeon(1));
    std::printf("seed 1: %zu walls, checksum 0x%08X\n", generate_dungeon(1).walls.size(), sum);
    CHECK(sum == 0xE0EB1DCEu, 1u);
    std::size_t const chunks = dungeon_wall_chunks(generate_dungeon(1), 40.0f, renderer::Color::White).size();
    std::printf("seed 1: %zu wall chunks\n", chunks);
    CHECK(chunks > 1, 1u);

    std::printf("%d failed\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
