// Headless tests of the building: its plan, shots, what falls. Run by ctest;
// --plan <seed> prints one instead.
#include "Building.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

using namespace tactical;

namespace {

int g_failures = 0;

#define CHECK(condition, seed)                                                                   \
    do {                                                                                         \
        if (!(condition)) {                                                                      \
            ++g_failures;                                                                        \
            std::printf("  FAILED %s:%d: %s (seed %u)\n", __FILE__, __LINE__, #condition, seed); \
        }                                                                                        \
    } while (0)

// What can be walked on from the way in, without breaking anything: where a
// square of three blocks fits, as high as a door.
std::vector<bool> reached(Building const& building)
{
    std::vector<bool> seen(static_cast<std::size_t>(kBlocks.x * kBlocks.y), false);
    std::vector<glm::ivec2> to_visit;
    auto const visit = [&](int x, int y) {
        if (x < 1 || y < 1 || x >= kBlocks.x - 1 || y >= kBlocks.y || seen[static_cast<std::size_t>(y * kBlocks.x + x)])
            return;
        for (int z = 0; z < kDoorHeight; ++z)
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i)
                    if (building.at({ x + i, y + j, z }) != Material::None)
                        return;
        seen[static_cast<std::size_t>(y * kBlocks.x + x)] = true;
        to_visit.push_back({ x, y });
    };
    visit(building.entrance() * kCell + kCell / 2, kBlocks.y - 1);
    while (!to_visit.empty()) {
        glm::ivec2 const at = to_visit.back();
        to_visit.pop_back();
        visit(at.x - 1, at.y);
        visit(at.x + 1, at.y);
        visit(at.x, at.y - 1);
        visit(at.x, at.y + 1);
    }
    return seen;
}

void print(Building const& building)
{
    std::set<std::pair<int, int>> targets;
    for (auto const& target : building.targets())
        targets.insert({ target.cell.x * kCell + kCell / 2, target.cell.y * kCell + kCell / 2 });
    for (int y = 0; y < kBlocks.y; y += 2) {
        for (int x = 0; x < kBlocks.x; ++x) {
            Material const low = building.at({ x, y, 0 });
            bool const window = low != Material::None && building.at({ x, y, 5 }) == Material::None;
            std::putchar(targets.contains({ x, y }) ? 'T' : window ? 'o' : low == Material::Hard ? '#' : low == Material::Soft ? '+' : ' ');
        }
        std::putchar('\n');
    }
}

void check_plan(std::uint32_t seed)
{
    Building building(seed);
    Building const again(seed);
    bool same = building.targets().size() == again.targets().size() && building.entrance() == again.entrance();
    std::size_t solid = 0;
    for (int z = 0; z < kBlocks.z; ++z)
        for (int y = 0; y < kBlocks.y; ++y)
            for (int x = 0; x < kBlocks.x; ++x) {
                same = same && building.at({ x, y, z }) == again.at({ x, y, z });
                solid += building.at({ x, y, z }) != Material::None;
            }
    CHECK(same, seed);
    CHECK(building.rooms().size() >= 6, seed);
    CHECK(building.targets().size() >= 5, seed);

    auto const seen = reached(building);
    for (int cy = 0; cy < kCellsY; ++cy)
        for (int cx = 0; cx < kCellsX; ++cx)
            CHECK(seen[static_cast<std::size_t>((cy * kCell + 4) * kBlocks.x + cx * kCell + 4)], seed);
    CHECK(building.take_loose().empty(), seed);

    // Every block in one box, of its own material.
    std::set<std::tuple<int, int, int>> covered;
    std::size_t total = 0;
    for (int chunk = 0; chunk < Building::kChunksX * Building::kChunksY; ++chunk)
        for (auto const& box : building.boxes(chunk))
            for (int z = 0; z < box.size.z; ++z)
                for (int y = 0; y < box.size.y; ++y)
                    for (int x = 0; x < box.size.x; ++x) {
                        glm::ivec3 const at = box.low + glm::ivec3{ x, y, z };
                        CHECK(building.at(at) == box.material, seed);
                        covered.insert({ at.x, at.y, at.z });
                        ++total;
                    }
    CHECK(total == solid && covered.size() == solid, seed);
}

// A soft wall alone, along x, ten blocks long.
Building one_wall()
{
    Building building;
    for (int x = 10; x < 20; ++x)
        for (int z = 0; z < kBlocks.z; ++z)
            building.set({ x, 12, z }, Material::Soft);
    building.take_changed();
    return building;
}

void check_shots()
{
    Building building = one_wall();
    glm::vec3 const from = block_center({ 14, 20, 5 });
    auto hit = building.trace(from, { 0.0f, -1.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->block == glm::ivec3(14, 12, 5) && hit->normal == glm::vec3(0.0f, 1.0f, 0.0f), 0u);
    CHECK(hit && std::abs(hit->distance - 7.5f * kBlock) < 0.01f, 0u);
    CHECK(!building.trace(from, { 0.0f, -1.0f, 0.0f }, 100.0f), 0u);
    CHECK(!building.trace(from, { 0.0f, 1.0f, 0.0f }, 5000.0f), 0u);
    // Slanted, from outside the grid.
    glm::vec3 const target = block_center({ 17, 12, 3 });
    glm::vec3 const away = target + glm::vec3{ 300.0f, 5000.0f, 400.0f };
    hit = building.trace(away, target - away, 10000.0f);
    CHECK(hit && hit->block == glm::ivec3(17, 12, 3), 0u);

    CHECK(building.shoot_out({ 14, 12, 5 }) && !building.shoot_out({ 14, 12, 5 }), 0u);
    CHECK(building.take_changed() == std::vector<int>{ 1 * Building::kChunksX + 1 }, 0u);
    CHECK(!building.trace(from, { 0.0f, -1.0f, 0.0f }, 1000.0f), 0u);
    CHECK(building.take_loose().empty(), 0u);

    building.set({ 14, 12, 4 }, Material::Hard);
    CHECK(!building.shoot_out({ 14, 12, 4 }), 0u);
}

void check_falls()
{
    // Cut all along, at half height: the top comes down.
    Building building = one_wall();
    for (int x = 10; x < 19; ++x)
        building.shoot_out({ x, 12, 4 });
    CHECK(building.take_loose().empty(), 0u);
    building.shoot_out({ 19, 12, 4 });
    CHECK(building.take_loose().size() == 50, 0u);
    CHECK(building.at({ 12, 12, 7 }) == Material::None && building.at({ 12, 12, 3 }) == Material::Soft, 0u);

    // A charge: a doorway, and nothing else falls.
    building = one_wall();
    CHECK(building.breach({ 14, 12, 6 }, { 0.0f, 1.0f, 0.0f }).size() == 5u * kDoorHeight, 0u);
    CHECK(building.take_loose().empty(), 0u);
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s [--plan <seed>]\nTests the buildings of tactical, or prints the plan of one:\n"
            "# hard wall, + soft wall, o window, T target.\nExample: %s --plan 7\n", argv[0], argv[0]);
        return 0;
    }
    if (argc > 2 && !std::strcmp(argv[1], "--plan")) {
        print(Building(static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10))));
        return 0;
    }
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
        check_plan(seed);
    check_shots();
    check_falls();
    std::printf("%s building, %d failed\n", g_failures == 0 ? "[ ok ]" : "[FAIL]", g_failures);
    return g_failures == 0 ? 0 : 1;
}
