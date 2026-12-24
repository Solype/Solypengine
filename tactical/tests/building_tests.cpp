#include <algorithm>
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
// Buildings with walls on a hard base.
int g_above = 0;
int g_trapdoors = 0;
int g_storeys = 0;
int g_open = 0;
int g_barricades = 0;
int g_windows = 0;
int g_boarded = 0;
long g_floor = 0;
long g_wide = 0;
int g_rooms = 0;
int g_posts = 0;

#define CHECK(condition, seed)                                                                   \
    do {                                                                                         \
        if (!(condition)) {                                                                      \
            ++g_failures;                                                                        \
            std::printf("  FAILED %s:%d: %s (seed %u)\n", __FILE__, __LINE__, #condition, seed); \
        }                                                                                        \
    } while (0)

// The blocks linked to the ground.
std::size_t standing(Building const& building)
{
    std::vector<bool> seen(static_cast<std::size_t>(kBlocks.x * kBlocks.y * kBlocks.z), false);
    std::vector<glm::ivec3> found;
    auto const visit = [&](glm::ivec3 at) {
        if (building.at(at) == Material::None)
            return;
        auto here = seen[static_cast<std::size_t>((at.z * kBlocks.y + at.y) * kBlocks.x + at.x)];
        if (!here)
            found.push_back(at);
        here = true;
    };
    for (int i = 0; i < kBlocks.x * kBlocks.y; ++i)
        visit({ i % kBlocks.x, i / kBlocks.x, 0 });
    for (std::size_t i = 0; i < found.size(); ++i)
        for (int axis = 0; axis < 3; ++axis)
            for (int const side : { -1, 1 }) {
                glm::ivec3 at = found[i];
                at[axis] += side;
                visit(at);
            }
    return found.size();
}

std::size_t place(glm::ivec3 spot) { return static_cast<std::size_t>((spot.z * kBlocks.y + spot.y) * kBlocks.x + spot.x); }
// What can be walked on from the way in, without breaking anything, the
// stairs included.
std::vector<bool> reached(Building const& building)
{
    std::vector<bool> seen(static_cast<std::size_t>(kBlocks.x * kBlocks.y * kMaxStoreys), false);
    std::vector<glm::ivec3> to_visit;
    auto const visit = [&](glm::ivec3 spot) {
        if (!building.walkable(spot) || seen[place(spot)])
            return;
        seen[place(spot)] = true;
        to_visit.push_back(spot);
    };
    visit({ building.entrance() * kCell + kCell / 2, kBlocks.y - 2, 0 });
    while (!to_visit.empty()) {
        glm::ivec3 const at = to_visit.back();
        to_visit.pop_back();
        for (glm::ivec2 const way : { glm::ivec2{ 1, 0 }, glm::ivec2{ -1, 0 }, glm::ivec2{ 0, 1 }, glm::ivec2{ 0, -1 } }) {
            visit(building.beside(at, way));
        }
    }
    return seen;
}

void print(Building const& building)
{
    for (int storey = 0; storey < building.storeys(); ++storey) {
        std::set<std::pair<int, int>> targets, crates;
        for (auto const& target : building.targets())
            if (target.storey == storey)
                targets.insert({ target.block.x, target.block.y });
        for (glm::ivec3 const crate : building.crates())
            for (int i = 0; i < 16 && crate.z == storey; ++i)
                crates.insert({ crate.x + i % 4, crate.y + i / 4 });
        std::printf("Storey %d\n", storey);
        for (int y = 0; y < kBlocks.y; ++y) {
            for (int x = 0; x < kBlocks.x; ++x) {
                auto const at = [&](int z) { return building.at({ x, y, storey * kStorey + z }); };
                Material seen = Material::None;
                for (int z = 0; z < kDoorHeight && seen == Material::None; ++z)
                    seen = at(z);
                bool const wall = seen == Material::Hard || seen == Material::Soft || seen == Material::Reinforced;
                bool const window = wall && at(5) == Material::None;
                bool const base = seen == Material::Hard && (at(6) == Material::Soft || at(6) == Material::Reinforced);
                bool const out = !building.covers({ x / kCell, y / kCell }) && seen == Material::None;
                std::putchar(targets.contains({ x, y }) ? 'T' : crates.contains({ x, y }) ? 'x' : window ? 'o' : base ? '=' : out ? '.' : " +#%___Hwfcm/"[static_cast<int>(seen)]);
            }
            std::putchar('\n');
        }
        for (auto const& room : building.rooms())
            if (room.storey == storey)
                std::printf("%2d-%2d, %2d-%2d: %s\n", room.low.x, room.high.x, room.low.y, room.high.y, name_of(room.kind));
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
                same = same && building.at({ x, y, z }) == again.at({ x, y, z }) && building.finish_at({ x, y, z }) == again.finish_at({ x, y, z });
                solid += building.at({ x, y, z }) != Material::None;
            }
    CHECK(same, seed);
    CHECK(building.rooms().size() >= 6, seed);
    CHECK(building.targets().size() >= 5u * static_cast<std::size_t>(building.storeys()) - 2u, seed);
    CHECK(building.storeys() >= 2 && building.storeys() <= kMaxStoreys && building.stairs().size() == 2, seed);

    auto const seen = reached(building);
    std::set<RoomKind> kinds;
    int cells = 0;
    for (auto const& room : building.rooms()) {
        // Furnished, and still walked in, over a good part of it.
        int walked = 0;
        int furniture = 0;
        for (int y = room.low.y * kCell + 1; y < room.high.y * kCell; ++y)
            for (int x = room.low.x * kCell + 1; x < room.high.x * kCell; ++x) {
                walked += seen[place({ x, y, room.storey })];
                furniture += building.at({ x, y, room.storey * kStorey }) != Material::None;
            }
        int const size = (room.high.x - room.low.x) * (room.high.y - room.low.y);
        CHECK(walked >= size * 4, seed);
        CHECK(furniture > 0 || room.kind == RoomKind::Stairs, seed);
        kinds.insert(room.kind);
        cells += size;
    }
    // Not a plain box, the same on each storey, and no hole in its floors.
    int covered_cells = 0;
    for (int y = 0; y < kCellsY; ++y)
        for (int x = 0; x < kCellsX; ++x) {
            covered_cells += building.covers({ x, y });
            for (int storey = 0; storey < building.storeys(); ++storey) {
                glm::ivec2 const middle = glm::ivec2{ x, y } * kCell + kCell / 2;
                bool stairs = false;
                for (auto const& one : building.stairs())
                    stairs = stairs || (glm::all(glm::greaterThanEqual(middle, one.low)) && glm::all(glm::lessThan(middle, one.high)));
                bool const slab = building.at({ middle, storey * kStorey + kStorey - 1 }) != Material::None;
                CHECK(slab == building.covers({ x, y }) || (stairs && storey + 1 < building.storeys()), seed);
            }
        }
    CHECK(covered_cells < kCellsX * kCellsY && covered_cells > kCellsX * kCellsY / 2, seed);
    CHECK(cells == covered_cells * building.storeys(), seed);
    CHECK(kinds.size() >= 6, seed);
    for (auto const& target : building.targets()) {
        CHECK(seen[place({ target.block, target.storey })], seed);
        CHECK(building.room_at(on_floor(target.block, target.storey)) != nullptr, seed);
    }
    CHECK(standing(building) == solid, seed);

    // Walls in part hard, in part soft: side by side, and one above the other.
    int beside = 0;
    int above = 0;
    int reinforced = 0;
    int soft = 0;
    for (int y = 1; y < kBlocks.y - 1; ++y)
        for (int x = 1; x < kBlocks.x - 1; ++x) {
            glm::ivec3 const at{ x, y, 0 };
            auto const light = [&](glm::ivec3 there) { return building.at(there) == Material::Soft || building.at(there) == Material::Reinforced; };
            above += building.at(at) == Material::Hard && light({ x, y, 6 });
            reinforced += building.at({ x, y, 6 }) == Material::Reinforced;
            soft += building.at({ x, y, 6 }) == Material::Soft;
            for (glm::ivec3 const way : { glm::ivec3{ 1, 0, 0 }, glm::ivec3{ 0, 1, 0 } }) {
                // Three of each: not only where walls meet.
                bool whole = true;
                for (int i = 0; i < 3; ++i)
                    whole = whole && at.x + way.x * 3 < kBlocks.x && at.y + way.y * 3 < kBlocks.y && light(at + way * i)
                        && building.at(at - way * (i + 1)) == Material::Hard;
                beside += whole;
            }
        }
    CHECK(beside > 0, seed);
    CHECK(soft > 0 && reinforced > soft, seed);
    g_above += above > 0;

    // Every block in one box, of its own material.
    std::vector<bool> covered(static_cast<std::size_t>(kBlocks.x * kBlocks.y * kBlocks.z), false);
    std::size_t total = 0;
    for (int chunk = 0; chunk < Building::kChunks; ++chunk)
        for (auto const& box : building.boxes(chunk))
            for (int z = 0; z < box.size.z; ++z)
                for (int y = 0; y < box.size.y; ++y)
                    for (int x = 0; x < box.size.x; ++x) {
                        glm::ivec3 const at = box.low + glm::ivec3{ x, y, z };
                        CHECK(building.at(at) == box.material, seed);
                        auto once = covered[static_cast<std::size_t>((at.z * kBlocks.y + at.y) * kBlocks.x + at.x)];
                        total += !once;
                        CHECK(!once, seed);
                        once = true;
                    }
    CHECK(total == solid, seed);
}

// Furniture is only seen by its details: each of its blocks shows, and what
// is shown goes with the blocks that hold it.
void check_details(std::uint32_t seed)
{
    Building building(seed);
    std::set<std::tuple<int, int, int>> shown;
    std::size_t count = 0;
    auto const all = [&building] {
        std::vector<Detail> every;
        for (int chunk = 0; chunk < Building::kChunks; ++chunk)
            for (Detail const& detail : building.details(chunk))
                every.push_back(detail);
        return every;
    };
    for (Detail const& detail : all()) {
        ++count;
        CHECK(glm::all(glm::lessThan(detail.low, detail.high)), seed);
        glm::ivec3 const low(glm::floor(detail.low / kBlock + 0.001f));
        glm::ivec3 const high(glm::ceil(detail.high / kBlock - 0.001f));
        for (int z = low.z; z < high.z; ++z)
            for (int y = low.y; y < high.y; ++y)
                for (int x = low.x; x < high.x; ++x)
                    shown.insert({ x, y, z });
    }
    // What is drawn at each frame.
    CHECK(count > 1000 && count < 30000, seed);
    int unseen = 0;
    for (int z = 0; z < kBlocks.z; ++z)
        for (int y = 0; y < kBlocks.y; ++y)
            for (int x = 0; x < kBlocks.x; ++x) {
                unseen += furniture(building.at({ x, y, z })) && building.at({ x, y, z }) != Material::Stairs && !shown.contains({ x, y, z });
                if (building.at({ x, y, z }) != Material::None && x > kBlocks.x / 2)
                    building.set({ x, y, z }, Material::None);
            }
    CHECK(unseen == 0, seed);
    // Half of it gone: nothing left floating there.
    float const edge = static_cast<float>(kBlocks.x / 2 + 1) * kBlock;
    std::size_t left = 0;
    for (Detail const& detail : all()) {
        ++left;
        CHECK(detail.whole || detail.low.x < edge + kBlock, seed);
    }
    CHECK(left > 0 && left < count, seed);
    for (int i = 0; i < kBlocks.x * kBlocks.y * kBlocks.z; ++i)
        building.set({ i % kBlocks.x, i / kBlocks.x % kBlocks.y, i / kBlocks.x / kBlocks.y }, Material::None);
    CHECK(all().empty(), seed);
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

    // A wall holds for a few bullets, each block its own; furniture doesn't.
    auto const shoot = [&building](glm::ivec3 block, Punch punch = {}) { return building.shoot(block, { 0.0f, 1.0f, 0.0f }, punch).size(); };
    for (int i = 1; i < kWallStrength; ++i)
        CHECK(shoot({ 16, 12, 5 }) == 0, 0u);
    CHECK(shoot({ 17, 12, 5 }) == 0 && shoot({ 16, 12, 5 }) == 1 && shoot({ 16, 12, 5 }) == 0, 0u);
    building.set({ 16, 12, 5 }, Material::Soft);
    CHECK(shoot({ 16, 12, 5 }) == 0, 0u);
    building.set({ 16, 12, 5 }, Material::Wood);
    CHECK(shoot({ 16, 12, 5 }) == 1, 0u);
    // Other weapons: at once, sooner, or several blocks.
    CHECK(shoot({ 12, 12, 8 }, { .power = kWallStrength }) == 1, 0u);
    CHECK(shoot({ 12, 12, 5 }, { .power = 2 }) == 0 && shoot({ 12, 12, 5 }, { .power = 2 }) == 1, 0u);
    CHECK(shoot({ 16, 12, 10 }, { .power = 100, .reach = 1 }) == 5 && building.at({ 17, 12, 11 }) == Material::Soft, 0u);

    // Reinforced: a charge only.
    building.set({ 14, 12, 6 }, Material::Reinforced);
    for (int i = 0; i < 50; ++i)
        CHECK(shoot({ 14, 12, 6 }, { .power = kWallStrength }) == 0, 0u);
    building.smash({ 14, 12, 6 }, { 0.0f, 1.0f, 0.0f });
    CHECK(building.at({ 14, 12, 6 }) == Material::Reinforced, 0u);
    building.breach({ 14, 12, 6 }, { 0.0f, 1.0f, 0.0f });
    CHECK(building.at({ 14, 12, 6 }) == Material::None, 0u);

    // In by one side, out by the other.
    glm::vec3 const in = block_corner({ 14, 12, 5 }) + glm::vec3(5.0f, kBlock, 5.0f);
    Building::Exit const exit = building.through({ 14, 12, 5 }, in, { 0.0f, -1.0f, 0.0f });
    CHECK(glm::distance(exit.point, in - glm::vec3(0.0f, kBlock, 0.0f)) < 0.01f && exit.normal == glm::vec3(0.0f, -1.0f, 0.0f), 0u);
    CHECK(block_behind(in, { 0.0f, 1.0f, 0.0f }) == glm::ivec3(14, 12, 5) && block_behind(exit.point, exit.normal) == glm::ivec3(14, 12, 5), 0u);
}

void check_falls()
{
    // Cut all along, at half height: the top comes down.
    Building building = one_wall();
    for (int x = 10; x < 19; ++x)
        building.shoot_out({ x, 12, 4 });
    CHECK(building.take_loose().empty(), 0u);
    building.shoot_out({ 19, 12, 4 });
    CHECK(building.take_loose().size() == 10u * static_cast<std::size_t>(kBlocks.z - 5), 0u);
    CHECK(building.at({ 12, 12, 7 }) == Material::None && building.at({ 12, 12, 3 }) == Material::Soft, 0u);

    // A charge: a window or the way below, and nothing else falls.
    building = one_wall();
    CHECK(building.breach({ 14, 12, 6 }, { 0.0f, 1.0f, 0.0f }).size() == 5u * (kDoorHeight - kWindowFrom), 0u);
    CHECK(building.at({ 14, 12, kWindowFrom - 1 }) == Material::Soft && building.at({ 14, 12, kWindowFrom }) == Material::None, 0u);
    CHECK(building.take_loose().empty(), 0u);
    building = one_wall();
    CHECK(building.breach({ 14, 12, 2 }, { 0.0f, 1.0f, 0.0f }).size() == 5u * kHatchHeight, 0u);
    CHECK(building.at({ 14, 12, 0 }) == Material::None && building.at({ 14, 12, kHatchHeight }) == Material::Soft, 0u);
    CHECK(building.take_loose().empty(), 0u);
    CHECK(building.smash({ 18, 12, 7 }, { 0.0f, 1.0f, 0.0f }).size() == 5, 0u);
    CHECK(building.take_loose().empty(), 0u);

    // Only what is above its hard base, and only up to its hard part.
    building = one_wall();
    for (int x = 10; x < 20; ++x)
        for (int z = 0; z < kBlocks.z; ++z)
            if (z < 4 || x >= 16)
                building.set({ x, 12, z }, Material::Hard);
    CHECK(building.breach({ 14, 12, 6 }, { 0.0f, 1.0f, 0.0f }).size() == 4u * (kDoorHeight - kWindowFrom), 0u);
    CHECK(building.at({ 14, 12, 3 }) == Material::Hard && building.at({ 16, 12, 6 }) == Material::Hard, 0u);
    CHECK(building.take_loose().empty(), 0u);
}

// From one target to each other: a way that goes through nothing.
// Floors that break, under some rooms only.
void check_floors(std::uint32_t seed)
{
    glm::vec3 const up{ 0.0f, 0.0f, 1.0f };
    Building const plan(seed);
    int boards = 0;
    for (Building::Room const& room : plan.rooms())
        for (int y = room.low.y * kCell; y <= room.high.y * kCell && room.storey > 0; ++y)
            for (int x = room.low.x * kCell; x <= room.high.x * kCell; ++x) {
                glm::ivec3 const block{ x, y, room.storey * kStorey - 1 };
                Material const material = plan.at(block);
                bool const inner = x > room.low.x * kCell && y > room.low.y * kCell && x < room.high.x * kCell && y < room.high.y * kCell;
                bool const light = material == Material::Floor || material == Material::Hatch || material == Material::Beam;
                CHECK(!light || !inner || light_floor(room.kind), seed);
                boards += light;
                if (material == Material::Floor && boards % 37 == 0) {
                    Building building = plan;
                    // Four bullets a board, from under as from over.
                    for (int i = 1; i < kWallStrength; ++i)
                        CHECK(building.shoot(block, i % 2 == 0 ? up : -up, {}).empty(), seed);
                    CHECK(building.shoot(block, up, {}).size() == 1, seed);
                    // A charge: all the boards around, never wide enough to fall.
                    building = plan;
                    auto const out = building.breach(block, up);
                    CHECK(out.size() >= 3 && building.at(block) == Material::None, seed);
                    building.take_loose();
                    CHECK(building.floor_under(on_floor(glm::ivec2(block), room.storey)) == static_cast<float>(room.storey) * kStoreyHeight, seed);
                    for (int j = -3; j <= 3; ++j)
                        for (int i = -3; i <= 3; ++i) {
                            glm::ivec3 const corner = block + glm::ivec3{ i, j, 0 };
                            int left = 0;
                            for (int k = 0; k < 9; ++k)
                                left += building.at(corner + glm::ivec3{ k % 3, k / 3, 0 }) != Material::None;
                            // The rest is a stairwell, or outside.
                            bool const in_room = glm::all(glm::greaterThanEqual(glm::ivec2(corner), room.low * kCell)) && glm::all(glm::lessThanEqual(glm::ivec2(corner) + 2, room.high * kCell));
                            CHECK(left > 0 || !in_room, seed);
                        }
                }
            }
    CHECK(boards > 100, seed);
    for (glm::ivec3 const trapdoor : plan.trapdoors()) {
        Building building = plan;
        glm::ivec3 const middle = trapdoor + glm::ivec3{ kTrapdoor / 2, kTrapdoor / 2, 0 };
        glm::ivec3 const block{ glm::ivec2(middle), trapdoor.z * kStorey - 1 };
        glm::vec3 const feet = on_floor(glm::ivec2(middle), trapdoor.z);
        CHECK(building.walkable(middle) && !building.falls(feet) && building.board_beside({ trapdoor.x - 1, trapdoor.y, block.z }) == glm::ivec3(trapdoor.x, trapdoor.y, block.z), seed);
        // From a corner of it, all goes; one falls there, and lands on a floor
        // one can walk away from.
        CHECK(building.breach({ trapdoor.x, trapdoor.y, block.z }, -up).size() == static_cast<std::size_t>(kTrapdoor * kTrapdoor) && building.take_loose().empty(), seed);
        CHECK(!building.walkable(middle) && building.falls(feet) && building.floor_under(feet) == feet.z - kStoreyHeight, seed);
        CHECK(building.empty(feet + glm::vec3(-60.0f, -60.0f, -kStoreyHeight + 1.0f), feet + glm::vec3(60.0f, 60.0f, 100.0f)), seed);
        CHECK(building.walkable(middle - glm::ivec3{ 0, 0, 1 }), seed);
        // Robots go around.
        for (glm::vec3 const point : building.path(on_floor(plan.targets().front().block, plan.targets().front().storey), feet))
            CHECK(!building.falls(point), seed);
    }
    g_trapdoors += static_cast<int>(plan.trapdoors().size());
}

// A picture falls with any of the blocks behind it, and is shown again by
// the chunk it is in.
void check_pictures(std::uint32_t seed)
{
    Building const plan(seed);
    int tried = 0;
    for (int chunk = 0; chunk < Building::kChunks && tried < 5; ++chunk)
        for (Detail const& picture : plan.details(chunk)) {
            if (!picture.whole || picture.held_to.x < 0 || picture.held_to == picture.held || plan.at(picture.held_to) != Material::Soft)
                continue;
            Building building = plan;
            building.take_changed();
            building.shoot_out(picture.held_to);
            auto const changed = building.take_changed();
            CHECK(std::ranges::find(changed, chunk) != changed.end(), seed);
            for (Detail const& left : building.details(chunk))
                CHECK(left.low != picture.low || left.high != picture.high, seed);
            ++tried;
            break;
        }
    CHECK(tried > 0, seed);
}

void check_paths(std::uint32_t seed)
{
    Building const building(seed);
    glm::vec3 const from = on_floor(building.targets().front().block, building.targets().front().storey);
    bool upstairs = false;
    for (auto const& target : building.targets()) {
        glm::vec3 const to = on_floor(target.block, target.storey);
        auto way = building.path(from, to);
        CHECK(!way.empty() && glm::distance(way.front(), to) < 1.0f, seed);
        // As a robot walks it: with the floor under its feet, never a step too high.
        glm::vec3 at = from;
        for (glm::vec2 last(from); !way.empty(); last = glm::vec2(way.back()), way.pop_back())
            for (int i = 0; i <= 200; ++i) {
                glm::vec3 const next(glm::mix(last, glm::vec2(way.back()), static_cast<float>(i) / 200.0f), at.z);
                float const floor = building.floor_under(next);
                CHECK(building.walkable(building.spot_of(next)) && std::abs(floor - at.z) < 25.0f, seed);
                upstairs = upstairs || building.stairs_under(next);
                at = { glm::vec2(next), floor };
            }
        CHECK(std::abs(at.z - to.z) < 1.0f, seed);
    }
    CHECK(upstairs, seed);
}

// Doors open or closed by boards, and an angle to hold on them.
void check_doors(std::uint32_t seed)
{
    Building const building(seed);
    g_storeys += building.storeys();
    for (Building::Door const& door : building.doors()) {
        (door.barricaded ? g_barricades : g_open) += 1;
        for (int i = -2; i <= 2; ++i)
            for (int z = 0; z < kDoorHeight; ++z) {
                glm::ivec3 const at{ door.middle.x + (door.along_x ? i : 0), door.middle.y + (door.along_x ? 0 : i), door.storey * kStorey + z };
                CHECK(building.at(at) == (door.barricaded ? Material::Barricade : Material::None), seed);
            }
    }
    // Windows: over a sill, open or boarded as a whole.
    for (int storey = 0; storey < building.storeys(); ++storey)
        for (int line = 0; line < kBlocks.x * kBlocks.y * 2; ++line) {
            bool const along_x = line % 2 == 0;
            glm::ivec3 const middle{ line / 2 % kBlocks.x, line / 2 / kBlocks.x, storey * kStorey };
            if (middle[along_x ? 0 : 1] % kCell != kCell / 2 || middle[along_x ? 1 : 0] % kCell != 0)
                continue;
            auto const at = [&](int i, int z) { return building.at(middle + (along_x ? glm::ivec3{ i, 0, z } : glm::ivec3{ 0, i, z })); };
            auto const wall = [](Material material) { return material == Material::Soft || material == Material::Hard || material == Material::Reinforced; };
            Material const inside = at(0, kWindowFrom);
            if (!wall(at(0, kWindowFrom - 1)) || (inside != Material::None && inside != Material::Barricade))
                continue;
            ++g_windows;
            g_boarded += inside == Material::Barricade;
            for (int i = -2; i <= 2; ++i)
                for (int z = kWindowFrom; z < kDoorHeight; ++z)
                    CHECK(at(i, z) == inside, seed);
        }
    // Ways 1.25 m wide between all the places of a room that have that much.
    for (Building::Room const& room : building.rooms()) {
        std::set<std::pair<int, int>> wide;
        glm::ivec2 const low = room.low * kCell;
        glm::ivec2 const high = room.high * kCell;
        for (int y = low.y + 3; y < high.y - 2; ++y)
            for (int x = low.x + 3; x < high.x - 2; ++x) {
                bool free = building.empty(block_corner({ x - 2, y - 2, room.storey * kStorey }) + 1.0f, block_corner({ x + 3, y + 3, room.storey * kStorey + kWalkHeight }) - 1.0f);
                for (glm::ivec3 const crate : building.crates())
                    free = free && (crate.z != room.storey || crate.x > x + 2 || crate.y > y + 2 || crate.x + 3 < x - 2 || crate.y + 3 < y - 2);
                if (free)
                    wide.insert({ x, y });
            }
        g_floor += (high.x - low.x - 5) * (high.y - low.y - 5);
        g_wide += static_cast<long>(wide.size());
        CHECK(!wide.empty(), seed);
        if (wide.empty() || room.kind == RoomKind::Stairs)
            continue;
        std::vector<std::pair<int, int>> to_visit{ *wide.begin() };
        wide.erase(wide.begin());
        while (!to_visit.empty()) {
            auto const [x, y] = to_visit.back();
            to_visit.pop_back();
            for (std::pair<int, int> const next : { std::pair{ x + 1, y }, std::pair{ x - 1, y }, std::pair{ x, y + 1 }, std::pair{ x, y - 1 } })
                if (wide.erase(next) > 0)
                    to_visit.push_back(next);
        }
        CHECK(wide.empty(), seed);
    }
    glm::vec3 const from = on_floor({ building.entrance() * kCell + kCell / 2, kBlocks.y - 1 });
    for (Building::Room const& room : building.rooms()) {
        if (room.kind == RoomKind::Stairs)
            continue;
        ++g_rooms;
        auto const first = building.post_in(room, from, {});
        if (!first)
            continue;
        ++g_posts;
        CHECK(building.room_at(first->feet) == &room && building.walkable(building.spot_of(first->feet)), seed);
        // In sight of the door, not facing it.
        auto const doors = building.doors_of(room, first->watched);
        glm::vec3 const away = first->feet - first->watched;
        glm::vec3 const way(doors.front().way, 0.0f);
        CHECK(doors.front().at == first->watched && building.sees(first->feet, first->watched + way * 35.0f), seed);
        CHECK(glm::length(away) >= 200.0f && glm::length(away - way * glm::dot(away, way)) > 0.29f * glm::length(away), seed);
        if (auto const second = building.post_in(room, from, { first->feet }))
            CHECK(glm::distance(first->feet, second->feet) >= 300.0f, seed);
    }
}

// Boards in a doorway, in the middle of a wall far thicker than them.
void check_barricade()
{
    glm::vec3 const north{ 0.0f, -1.0f, 0.0f };
    auto const closed = [] {
        Building building;
        for (int x = 8; x <= 16; ++x)
            for (int z = 0; z < kStorey; ++z) {
                bool const door = x >= 8 + kDoorFrom && x <= 8 + kDoorTo && z < kDoorHeight;
                building.set({ x, 16, z }, door ? Material::Barricade : Material::Reinforced, door ? barricade_finish(true) : std::uint8_t(0));
            }
        return building;
    };
    Building building = closed();
    glm::ivec3 const block{ 12, 16, 5 };
    glm::vec3 const from = block_center({ 12, 20, 5 });
    float const face = 4.0f * kBlock - kBarricade * 0.5f;
    auto const hit = building.trace(from, north, 1000.0f);
    CHECK(hit && hit->block == block && hit->normal == -north && std::abs(hit->distance - face) < 0.01f, 0u);
    CHECK(!building.trace(from, north, face - 1.0f) && building.trace(from, north, face + 1.0f), 0u);
    // Along it, in the thickness of the wall: beside it, or on its edge.
    building.set({ 9, 16, 5 }, Material::None);
    building.set({ 8, 16, 5 }, Material::None);
    glm::vec3 const beside = block_center({ 6, 16, 5 });
    auto const edge = building.trace(beside, { 1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(edge && edge->block == glm::ivec3(10, 16, 5) && edge->normal == glm::vec3(-1.0f, 0.0f, 0.0f), 0u);
    auto const past = building.trace(beside + glm::vec3(0.0f, 9.0f, 0.0f), { 1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(past && past->block == glm::ivec3(15, 16, 5), 0u);

    Building::Exit const exit = building.through(block, hit->point, north);
    CHECK(std::abs(glm::distance(exit.point, hit->point) - kBarricade) < 0.01f && exit.normal == north, 0u);
    CHECK(block_behind(hit->point, hit->normal) == block && block_behind(exit.point, exit.normal) == block, 0u);
    // Four bullets a block, two blows or one charge to walk through.
    for (int i = 1; i < kWallStrength; ++i)
        CHECK(building.shoot(block, -north, {}).empty(), 0u);
    CHECK(building.shoot(block, -north, {}).size() == 1, 0u);
    building = closed();
    CHECK(building.smash({ 12, 16, 6 }, -north).size() == 25 && building.smash({ 12, 16, 2 }, -north).size() == 20, 0u);
    CHECK(building.empty(block_corner({ 10, 16, 0 }) + 1.0f, block_corner({ 15, 17, kDoorHeight }) - 1.0f), 0u);
    building = closed();
    CHECK(building.breach({ 11, 16, 7 }, -north).size() == 45 && building.at({ 9, 16, 5 }) == Material::Reinforced, 0u);
}

// A wall across: no way, then one through a hole high enough, not a hatch.
void check_way_through()
{
    Building building;
    for (int x = 0; x < kBlocks.x; ++x)
        for (int z = 0; z < kBlocks.z; ++z)
            building.set({ x, 50, z }, Material::Soft);
    glm::vec3 const from = on_floor({ 40, 40 });
    glm::vec3 const to = on_floor({ 40, 60 });
    CHECK(building.path(from, to).empty(), 0u);
    CHECK(!building.breach({ 60, 50, 2 }, { 0.0f, 1.0f, 0.0f }).empty(), 0u);
    CHECK(building.path(from, to).empty(), 0u);
    CHECK(!building.breach({ 60, 50, 6 }, { 0.0f, 1.0f, 0.0f }).empty(), 0u);
    CHECK(building.path(from, to).size() >= 2, 0u);
    // A crate in it.
    CHECK(building.path(from, to, { on_floor({ 60, 50 }) }).empty(), 0u);
    // Already there, or nowhere near.
    CHECK(building.path(from, from).size() == 1, 0u);
    CHECK(building.path(from, { 0.0f, 90000.0f, 0.0f }).empty(), 0u);
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s [--plan <seed>]\nTests the buildings of tactical, or prints the plan of one:\n"
            "# hard wall, + soft wall, % reinforced wall, H barricade, = soft above a hard base, o window, w wood, f fabric, c ceramic, m metal, / stairs, x crate, T target, . outside.\nExample: %s --plan 7\n", argv[0], argv[0]);
        return 0;
    }
    if (argc > 2 && !std::strcmp(argv[1], "--plan")) {
        print(Building(static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10))));
        return 0;
    }
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
        check_plan(seed);
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
        check_details(seed);
    CHECK(g_above >= 30, 0u);
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
        check_floors(seed);
    CHECK(g_trapdoors >= 80, 0u);
    std::printf("%d trapdoors\n", g_trapdoors);
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
        check_paths(seed);
    for (std::uint32_t seed = 1; seed <= 5; ++seed)
        check_pictures(seed);
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
        check_doors(seed);
    std::printf("a storey: %.1f doors open, %.1f barricaded; an angle in %d rooms of %d\n", static_cast<double>(g_open) / g_storeys, static_cast<double>(g_barricades) / g_storeys, g_posts, g_rooms);
    CHECK(g_barricades > g_storeys && g_open < g_storeys * 13 && g_posts * 10 >= g_rooms * 9, 0u);
    std::printf("%d windows of %d boarded, %.0f%% of what they would be, unfurnished, is wide open\n", g_boarded, g_windows, 100.0 * static_cast<double>(g_wide) / static_cast<double>(g_floor));
    CHECK(g_boarded * 3 > g_windows && g_boarded * 3 < g_windows * 2 && g_wide * 100 > g_floor * 65, 0u);
    check_barricade();
    check_way_through();
    check_shots();
    check_falls();
    std::printf("%s building, %d failed\n", g_failures == 0 ? "[ ok ]" : "[FAIL]", g_failures);
    return g_failures == 0 ? 0 : 1;
}
