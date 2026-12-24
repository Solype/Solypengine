#include "Building.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <set>
#include <utility>

namespace tactical {

namespace {

// Along a wall seen from its side `normal`.
glm::ivec3 along_wall(glm::vec3 normal)
{
    return std::abs(normal.x) > 0.5f ? glm::ivec3{ 0, 1, 0 } : glm::ivec3{ 1, 0, 0 };
}
// Across it: up, but for a floor.
glm::ivec3 up_wall(glm::vec3 normal) { return std::abs(normal.z) > 0.5f ? glm::ivec3{ 0, 1, 0 } : glm::ivec3{ 0, 0, 1 }; }

}

bool Building::inside(glm::ivec3 block)
{
    return block.x >= 0 && block.y >= 0 && block.z >= 0 && block.x < kBlocks.x && block.y < kBlocks.y
        && block.z < kBlocks.z;
}

std::size_t Building::index(glm::ivec3 block)
{
    return static_cast<std::size_t>((block.z * kBlocks.y + block.y) * kBlocks.x + block.x);
}

std::size_t Building::chunk_of(glm::ivec3 block)
{
    return static_cast<std::size_t>((block.z / kStorey * kChunksY + block.y / kCell) * kChunksX + block.x / kCell);
}

bool Building::covers(glm::ivec2 cell) const
{
    // One with no plan is all inside.
    return cell.x >= 0 && cell.y >= 0 && cell.x < kCellsX && cell.y < kCellsY
        && (_covered.empty() || _covered[static_cast<std::size_t>(cell.y * kCellsX + cell.x)]);
}

std::uint8_t Building::finish_at(glm::ivec3 block) const
{
    return inside(block) ? _finish[index(block)] : std::uint8_t(0);
}

Material Building::at(glm::ivec3 block) const
{
    return inside(block) ? _blocks[index(block)] : Material::None;
}

void Building::set(glm::ivec3 block, Material material, std::uint8_t finish)
{
    if (!inside(block))
        return;
    Material& there = _blocks[index(block)];
    if (block.z % kStorey < kWalkHeight && (material == Material::None) != (there == Material::None) && part_at(glm::ivec2(block)) == Part::None) {
        std::uint8_t& count = _in_the_way[index({ block.x, block.y, block.z / kStorey })];
        material == Material::None ? --count : ++count;
    }
    if (material == Material::None && there != Material::None)
        _gone.push_back(block);
    if (there == Material::Hatch && material == Material::None && block.z / kStorey + 1 < _storeys)
        _open[index({ block.x, block.y, block.z / kStorey + 1 })] = true;
    // The beams beside are bare from now on, see details.
    if (wears(there) && there != Material::Soft)
        for (glm::ivec3 const side : { glm::ivec3{ 1, 0, 0 }, glm::ivec3{ -1, 0, 0 }, glm::ivec3{ 0, 1, 0 }, glm::ivec3{ 0, -1, 0 } })
            if (inside(block + side))
                _changed[chunk_of(block + side)] = true;
    there = material;
    _worn[index(block)] = 0;
    _finish[index(block)] = finish;
    _changed[chunk_of(block)] = true;
}

std::optional<Building::Hit> Building::trace(glm::vec3 origin, glm::vec3 direction, float max_distance) const
{
    float const length = glm::length(direction);
    if (length <= 0.0f)
        return std::nullopt;
    direction /= length;

    // From block to block, through the side met first.
    glm::vec3 const start = (origin - block_corner({ 0, 0, 0 })) / kBlock;
    glm::ivec3 block(glm::floor(start));
    glm::ivec3 step{ 0 };
    glm::vec3 next(std::numeric_limits<float>::infinity());
    glm::vec3 each = next;
    for (int i = 0; i < 3; ++i) {
        if (direction[i] == 0.0f)
            continue;
        step[i] = direction[i] > 0.0f ? 1 : -1;
        each[i] = kBlock / std::abs(direction[i]);
        float const to_side = direction[i] > 0.0f ? std::floor(start[i]) + 1.0f - start[i] : start[i] - std::floor(start[i]);
        next[i] = to_side * each[i];
    }
    float distance = 0.0f;
    glm::vec3 normal = -direction;
    while (distance <= max_distance) {
        int const axis = next.x <= next.y && next.x <= next.z ? 0 : next.y <= next.z ? 1 : 2;
        if (Material const material = at(block); material == Material::Barricade) {
            // In the middle of its block: met later, or not at all.
            int const across = finish_at(block) % 2;
            Solid const solid = solid_of(block, glm::ivec3(1), material, finish_at(block));
            float in = distance;
            float out = next[axis];
            if (direction[across] != 0.0f) {
                bool const up = direction[across] > 0.0f;
                in = ((up ? solid.low : solid.high)[across] - origin[across]) / direction[across];
                out = std::min(out, ((up ? solid.high : solid.low)[across] - origin[across]) / direction[across]);
            } else if (origin[across] < solid.low[across] || origin[across] > solid.high[across]) {
                out = -1.0f;
            }
            if (std::max(in, distance) <= std::min(out, max_distance)) {
                if (in > distance) {
                    normal = glm::vec3(0.0f);
                    normal[across] = direction[across] > 0.0f ? -1.0f : 1.0f;
                }
                in = std::max(in, distance);
                return Hit{ block, material, in, origin + direction * in, normal };
            }
        } else if (material != Material::None) {
            return Hit{ block, material, distance, origin + direction * distance, normal };
        }
        distance = next[axis];
        next[axis] += each[axis];
        block[axis] += step[axis];
        normal = glm::vec3(0.0f);
        normal[axis] = static_cast<float>(-step[axis]);
    }
    return std::nullopt;
}

Building::Exit Building::through(glm::ivec3 block, glm::vec3 point, glm::vec3 direction) const
{
    Solid const solid = solid_of(block, glm::ivec3(1), at(block), finish_at(block));
    float least = std::numeric_limits<float>::infinity();
    glm::vec3 normal{ 0.0f };
    for (int i = 0; i < 3; ++i) {
        if (direction[i] == 0.0f)
            continue;
        float const away = ((direction[i] > 0.0f ? solid.high : solid.low)[i] - point[i]) / direction[i];
        if (away < least) {
            least = away;
            normal = glm::vec3(0.0f);
            normal[i] = direction[i] > 0.0f ? 1.0f : -1.0f;
        }
    }
    return { point + direction * least, normal };
}

std::vector<Building::Block> Building::shoot(glm::ivec3 block, glm::vec3 normal, Punch punch)
{
    glm::ivec3 const along = along_wall(normal);
    glm::ivec3 const up = up_wall(normal);
    std::vector<Block> out;
    for (int z = -punch.reach; z <= punch.reach; ++z)
        for (int i = -punch.reach; i <= punch.reach; ++i) {
            glm::ivec3 const there = block + along * i + up * z;
            if (i * i + z * z > punch.reach * punch.reach)
                continue;
            if (wears(at(there))) {
                std::uint8_t& worn = _worn[index(there)];
                worn = static_cast<std::uint8_t>(std::min(worn + punch.power, kWallStrength));
                if (worn < kWallStrength)
                    continue;
            }
            if (auto const taken = shoot_out(there))
                out.push_back(*taken);
        }
    return out;
}

std::optional<Building::Block> Building::shoot_out(glm::ivec3 block)
{
    Material const material = at(block);
    if (!breaks(material))
        return std::nullopt;
    Block const taken{ block, material, finish_at(block) };
    set(block, Material::None);
    return taken;
}

std::vector<Building::Block> Building::breach(glm::ivec3 block, glm::vec3 normal)
{
    glm::ivec3 const along = along_wall(normal);
    std::vector<Block> out;
    if (std::abs(normal.z) > 0.5f) {
        bool const trapdoor = at(block) == Material::Hatch;
        int const reach = trapdoor ? kTrapdoor - 1 : 2;
        for (int y = -reach; y <= reach; ++y)
            for (int x = -reach; x <= reach; ++x)
                if (glm::ivec3 const there = block + glm::ivec3{ x, y, 0 }; at(there) == (trapdoor ? Material::Hatch : Material::Floor)) {
                    out.push_back({ there, at(there), finish_at(there) });
                    set(there, Material::None);
                }
        return out;
    }
    int const floor = block.z / kStorey * kStorey;
    if (at(block) == Material::Barricade) {
        // All of it.
        glm::ivec3 const first = block - along * ((along.x != 0 ? block.x : block.y) % kCell - kDoorFrom);
        for (int i = 0; i <= kDoorTo - kDoorFrom; ++i)
            for (int z = 0; z < kDoorHeight; ++z)
                if (glm::ivec3 const there{ glm::ivec2(first + along * i), floor + z }; at(there) == Material::Barricade)
                    if (auto const taken = shoot_out(there))
                        out.push_back(*taken);
        return out;
    }
    bool const window = block.z - floor >= kHatchHeight;
    for (int i = -2; i <= 2; ++i)
        for (int z = window ? kWindowFrom : 0; z < (window ? kDoorHeight : kHatchHeight); ++z)
            if (glm::ivec3 const there{ block.x + along.x * i, block.y + along.y * i, floor + z }; blows_up(at(there))) {
                out.push_back({ there, at(there), finish_at(there) });
                set(there, Material::None);
            }
    return out;
}

std::vector<Building::Block> Building::smash(glm::ivec3 block, glm::vec3 normal)
{
    glm::ivec3 const up = up_wall(normal);
    glm::ivec3 const along = along_wall(normal);
    std::vector<Block> out;
    if (at(block) == Material::Barricade) {
        // Two blows, one high and one low, and one walks through.
        for (int z = -2; z <= 2; ++z)
            for (int i = -2; i <= 2; ++i)
                if (glm::ivec3 const there = block + along * i + up * z; at(there) == Material::Barricade)
                    if (auto const taken = shoot_out(there))
                        out.push_back(*taken);
        return out;
    }
    for (glm::ivec3 const at : { block, block + along, block - along, block + up, block - up })
        if (auto const taken = shoot_out(at))
            out.push_back(*taken);
    return out;
}

glm::ivec3 Building::board_beside(glm::ivec3 block) const
{
    if (at(block) != Material::Beam)
        return block;
    for (Material const wanted : { Material::Hatch, Material::Floor })
        for (glm::ivec3 const side : { glm::ivec3{ 1, 0, 0 }, glm::ivec3{ -1, 0, 0 }, glm::ivec3{ 0, 1, 0 }, glm::ivec3{ 0, -1, 0 } })
            if (at(block + side) == wanted)
                return block + side;
    return block;
}

bool Building::falls(glm::vec3 feet) const
{
    glm::ivec3 const spot = spot_of(feet);
    return inside({ spot.x, spot.y, 0 }) && _open[index(spot)];
}

bool Building::empty(glm::vec3 low, glm::vec3 high) const
{
    glm::vec3 const corner = block_corner({ 0, 0, 0 });
    glm::ivec3 const from(glm::floor((low - corner) / kBlock));
    glm::ivec3 const to(glm::floor((high - corner) / kBlock));
    for (int z = from.z; z <= to.z; ++z)
        for (int y = from.y; y <= to.y; ++y)
            for (int x = from.x; x <= to.x; ++x)
                if (at({ x, y, z }) != Material::None)
                    return false;
    return true;
}

Building::Part Building::part_at(glm::ivec2 block) const
{
    return inside({ block, 0 }) ? _parts[static_cast<std::size_t>(block.y * kBlocks.x + block.x)] : Part::None;
}

void Building::add_stairs(Stairs const& stairs)
{
    int const across = 1 - stairs.along;
    for (int y = stairs.low.y; y < stairs.high.y; ++y)
        for (int x = stairs.low.x; x < stairs.high.x; ++x) {
            glm::ivec2 const at{ x, y };
            int const row = stairs.way > 0 ? at[stairs.along] - stairs.low[stairs.along] : stairs.high[stairs.along] - 1 - at[stairs.along];
            int const column = at[across] - stairs.low[across];
            _parts[static_cast<std::size_t>(y * kBlocks.x + x)] = row >= kFlight ? Part::Landing : column < kFlightWidth ? Part::Up
                : column > kFlightWidth ? Part::Over : Part::None;
        }
    _stairs.push_back(stairs);
}

float Building::stairs_height(glm::vec2 point, int storey) const
{
    // Ahead of the feet: over the edge of a floor before they are there.
    constexpr float kAhead = 12.0f;
    constexpr float kLength = static_cast<float>(kFlight) * kBlock;
    float const base = static_cast<float>(storey) * kStoreyHeight;
    glm::ivec2 const block = block_under(point);
    Part const part = part_at(block);
    if (part == Part::Up || part == Part::Over)
        for (Stairs const& stairs : _stairs) {
            if (block.x < stairs.low.x || block.y < stairs.low.y || block.x >= stairs.high.x || block.y >= stairs.high.y)
                continue;
            glm::vec2 const in = point - glm::vec2(block_corner({ 0, 0, 0 }));
            float const from = static_cast<float>(stairs.way > 0 ? stairs.low[stairs.along] : stairs.high[stairs.along]) * kBlock;
            float const away = (in[stairs.along] - from) * static_cast<float>(stairs.way);
            return part == Part::Up ? base + std::clamp((away + kAhead) / kLength, 0.0f, 1.0f) * kStoreyHeight * 0.5f
                                    : base + kStoreyHeight - std::clamp((away - kAhead) / kLength, 0.0f, 1.0f) * kStoreyHeight * 0.5f;
        }
    return base + kStoreyHeight * 0.5f;
}

glm::ivec3 Building::spot_of(glm::vec3 feet) const
{
    glm::ivec2 const block = block_under(glm::vec2(feet));
    if (part_at(block) == Part::None)
        return { block, std::clamp(static_cast<int>(std::floor((feet.z + 60.0f) / kStoreyHeight)), 0, _storeys - 1) };
    int best = 0;
    for (int storey = 1; storey < _storeys - 1; ++storey)
        if (std::abs(stairs_height(glm::vec2(feet), storey) - feet.z) < std::abs(stairs_height(glm::vec2(feet), best) - feet.z))
            best = storey;
    return { block, best };
}

std::optional<float> Building::stairs_under(glm::vec3 feet) const
{
    glm::ivec3 const spot = spot_of(feet);
    if (part_at(glm::ivec2(spot)) == Part::None || _storeys < 2)
        return std::nullopt;
    return stairs_height(glm::vec2(feet), spot.z);
}

std::optional<float> Building::footing(glm::vec3 feet) const
{
    if (auto const stairs = stairs_under(feet))
        return stairs;
    glm::ivec3 const spot = spot_of(feet);
    glm::ivec3 const under{ glm::ivec2(spot), spot.z * kStorey - 1 };
    if (spot.z == 0 || !inside(under) || at(under) != Material::None || _open[index(spot)])
        return std::nullopt;
    for (int axis = 0; axis < 2; ++axis)
        for (int away = -kBetweenBeams; away <= kBetweenBeams; ++away) {
            glm::ivec3 beam = under;
            beam[axis] += away;
            if (at(beam) == Material::Beam)
                return static_cast<float>(spot.z) * kStoreyHeight;
        }
    return std::nullopt;
}

float Building::floor_under(glm::vec3 feet) const
{
    auto const stairs = stairs_under(feet);
    return stairs ? *stairs : static_cast<float>(spot_of(feet).z - (falls(feet) ? 1 : 0)) * kStoreyHeight;
}

bool Building::walkable(glm::ivec3 spot) const
{
    if (spot.x < 1 || spot.y < 1 || spot.x >= kBlocks.x - 1 || spot.y >= kBlocks.y - 1 || spot.z < 0 || spot.z >= _storeys)
        return false;
    // Nothing goes up from the last one: a hole.
    if (part_at(glm::ivec2(spot)) != Part::None && spot.z == _storeys - 1)
        return false;
    for (int y = spot.y - 1; y <= spot.y + 1; ++y)
        for (int x = spot.x - 1; x <= spot.x + 1; ++x)
            if (_in_the_way[index({ x, y, spot.z })] != 0 || _open[index({ x, y, spot.z })])
                return false;
    return covers((glm::ivec2(spot) - 1) / kCell);
}

glm::ivec3 Building::beside(glm::ivec3 spot, glm::ivec2 way) const
{
    glm::ivec3 other = spot + glm::ivec3(way, 0);
    Part const from = part_at(glm::ivec2(spot));
    Part const to = part_at(glm::ivec2(other));
    if (from == Part::Over && to == Part::None)
        ++other.z;
    else if (from == Part::None && to == Part::Over)
        --other.z;
    return other;
}

std::vector<glm::vec3> Building::path(glm::vec3 from, glm::vec3 to, std::vector<glm::vec3> const& crates) const
{
    constexpr int kNone = -1;
    constexpr int kNear = 8;
    auto const spot_at = [](int index) { return glm::ivec3{ index % kBlocks.x, index / kBlocks.x % kBlocks.y, index / kBlocks.x / kBlocks.y }; };
    // Asked many times for each: found once.
    enum : std::uint8_t { kUnknown, kFree, kTaken };
    std::vector<std::uint8_t> known(_in_the_way.size(), kUnknown);
    for (glm::vec3 const crate : crates) {
        glm::ivec3 const at = spot_of(crate);
        for (int y = std::max(at.y - 3, 0); y <= std::min(at.y + 3, kBlocks.y - 1); ++y)
            for (int x = std::max(at.x - 3, 0); x <= std::min(at.x + 3, kBlocks.x - 1); ++x)
                known[index({ x, y, at.z })] = kTaken;
    }
    auto const free = [&](glm::ivec3 at) {
        if (!inside({ at.x, at.y, 0 }) || at.z < 0 || at.z >= _storeys)
            return false;
        std::uint8_t& here = known[index(at)];
        if (here == kUnknown)
            here = walkable(at) ? kFree : kTaken;
        return here == kFree;
    };
    auto const nearest = [&](glm::vec3 point) {
        glm::ivec3 const middle = spot_of(point);
        glm::ivec3 best(kNone);
        int least = std::numeric_limits<int>::max();
        for (int y = -kNear; y <= kNear; ++y)
            for (int x = -kNear; x <= kNear; ++x)
                if (int const away = x * x + y * y; away < least && free(middle + glm::ivec3{ x, y, 0 })) {
                    least = away;
                    best = middle + glm::ivec3{ x, y, 0 };
                }
        return best;
    };
    glm::ivec3 const start = nearest(from);
    glm::ivec3 const goal = nearest(to);
    if (start.x == kNone || goal.x == kNone)
        return {};

    // A*, 10 to the side, 14 across, never through a corner.
    auto const flat = [](glm::ivec2 a, glm::ivec2 b) {
        glm::ivec2 const away = glm::abs(a - b);
        return 10 * std::max(away.x, away.y) + 4 * std::min(away.x, away.y);
    };
    // To another storey, by the stairs.
    auto const left = [&](glm::ivec3 at) {
        if (at.z == goal.z || part_at(glm::ivec2(at)) != Part::None || part_at(glm::ivec2(goal)) != Part::None)
            return flat(glm::ivec2(at), glm::ivec2(goal));
        int least = std::numeric_limits<int>::max();
        for (Stairs const& stairs : _stairs) {
            glm::ivec2 foot = (stairs.low + stairs.high) / 2;
            foot[stairs.along] = stairs.way > 0 ? stairs.low[stairs.along] - 1 : stairs.high[stairs.along];
            least = std::min(least, flat(glm::ivec2(at), foot) + flat(foot, glm::ivec2(goal)));
        }
        return least + 20 * kFlight * std::abs(at.z - goal.z);
    };
    std::vector<int> cost(_in_the_way.size(), std::numeric_limits<int>::max());
    std::vector<int> before(_in_the_way.size(), kNone);
    using Next = std::pair<int, int>; // what it costs in all, at least, and where
    std::priority_queue<Next, std::vector<Next>, std::greater<>> next;
    cost[index(start)] = 0;
    next.emplace(left(start), static_cast<int>(index(start)));
    while (!next.empty()) {
        auto const [total, here] = next.top();
        next.pop();
        glm::ivec3 const at = spot_at(here);
        if (at == goal)
            break;
        if (total > cost[index(at)] + left(at))
            continue;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                glm::ivec3 const other = beside(at, { x, y });
                if ((x == 0 && y == 0) || !free(other) || !free(beside(at, { x, 0 })) || !free(beside(at, { 0, y })))
                    continue;
                int const there = cost[index(at)] + (x != 0 && y != 0 ? 14 : 10);
                if (there >= cost[index(other)])
                    continue;
                cost[index(other)] = there;
                before[index(other)] = here;
                next.emplace(there + left(other), static_cast<int>(index(other)));
            }
    }
    if (start != goal && before[index(goal)] == kNone)
        return {};

    // From the goal back, only where it has to turn, or leaves the stairs.
    auto const straight = [&](glm::ivec3 a, glm::ivec3 b) {
        if (a.z != b.z)
            return false;
        bool const over = part_at(glm::ivec2(a)) == Part::Over;
        // Every block the line touches, even by a corner.
        glm::ivec3 const away = glm::abs(b - a);
        int const along = away.x >= away.y ? 0 : 1;
        int const across = 1 - along;
        if (a[along] > b[along])
            std::swap(a, b);
        float const slope = static_cast<float>(b[across] - a[across]) / static_cast<float>(std::max(away[along], 1));
        for (int i = 0; i <= away[along]; ++i) {
            float const middle = static_cast<float>(a[across]) + slope * static_cast<float>(i);
            float const half = std::abs(slope) * 0.5f + 0.01f;
            for (int side = static_cast<int>(std::lround(middle - half)); side <= static_cast<int>(std::lround(middle + half)); ++side) {
                glm::ivec3 at = a;
                at[along] = a[along] + i;
                at[across] = side;
                Part const part = part_at(glm::ivec2(at));
                // From the landing to that flight is one storey, from the room isn't.
                if (!free(at) || (part == Part::Over) != over)
                    return false;
            }
        }
        return true;
    };
    auto const point_at = [&](glm::ivec3 spot) {
        glm::vec3 point = on_floor(glm::ivec2(spot), spot.z);
        if (part_at(glm::ivec2(spot)) != Part::None)
            point.z = stairs_height(glm::vec2(point), spot.z);
        return point;
    };
    std::vector<glm::vec3> points{ point_at(goal) };
    glm::ivec3 turn = goal;
    glm::ivec3 last = goal;
    for (int here = before[index(goal)]; here != kNone; here = before[static_cast<std::size_t>(here)]) {
        glm::ivec3 const at = spot_at(here);
        if (!straight(turn, at)) {
            points.push_back(point_at(last));
            turn = last;
        }
        last = at;
    }
    if (last != goal)
        points.push_back(point_at(last));
    return points;
}

std::vector<Building::Doorway> Building::doors_of(Room const& room, glm::vec3 from) const
{
    std::vector<Doorway> found;
    glm::ivec2 const low = room.low * kCell;
    glm::ivec2 const high = room.high * kCell;
    for (Door const& door : _doors) {
        int const across = door.along_x ? 1 : 0;
        if (door.storey != room.storey || door.middle[1 - across] <= low[1 - across] || door.middle[1 - across] >= high[1 - across]
            || (door.middle[across] != low[across] && door.middle[across] != high[across]))
            continue;
        glm::vec2 way(0.0f);
        way[across] = door.middle[across] == low[across] ? 1.0f : -1.0f;
        found.push_back({ on_floor(door.middle, door.storey), way });
    }
    std::ranges::stable_sort(found, {}, [from](Doorway const& one) { return glm::distance(one.at, from); });
    return found;
}

bool Building::sees(glm::vec3 feet, glm::vec3 other) const
{
    glm::vec3 const eye = feet + glm::vec3(0.0f, 0.0f, 160.0f);
    glm::vec3 const way = other + glm::vec3(0.0f, 0.0f, 120.0f) - eye;
    return !trace(eye, way, glm::length(way));
}

std::optional<glm::vec3> Building::angle_on(Doorway const& watched, glm::ivec2 low, glm::ivec2 high, int storey, std::vector<glm::vec3> const& taken) const
{
    constexpr int kStep = 3;
    constexpr float kNearest = 200.0f;
    constexpr float kFar = 800.0f;
    constexpr float kFarthest = 1300.0f;
    constexpr float kApart = 300.0f;
    constexpr float kFromDoors = 130.0f;
    bool const door = watched.way != glm::vec2(0.0f);
    // On this side of the door, which may be closed.
    glm::vec3 const seen = watched.at + glm::vec3(watched.way * 35.0f, 0.0f);
    std::optional<glm::vec3> best;
    float most = 0.0f;
    for (int y = low.y + 2; y < high.y; y += kStep)
        for (int x = low.x + 2; x < high.x; x += kStep) {
            glm::vec3 const feet = on_floor({ x, y }, storey);
            glm::vec2 const away(feet - watched.at);
            float const distance = glm::length(away);
            if (distance < kNearest || distance > kFarthest || part_at({ x, y }) != Part::None || !walkable({ x, y, storey }))
                continue;
            float const depth = glm::dot(away, watched.way);
            // How far from the middle of the door: a sine.
            float const aside = door ? std::sqrt(std::max(distance * distance - depth * depth, 0.0f)) / distance : 0.0f;
            if (door && (depth < 80.0f || aside < 0.3f))
                continue;
            glm::ivec3 const floor{ x, y, storey * kStorey };
            glm::vec3 const ahead(-away / distance, 0.0f);
            auto const stands = [&](float blocks, int height) {
                return at(floor + glm::ivec3(glm::round(ahead * blocks)) + glm::ivec3{ 0, 0, height }) != Material::None;
            };
            float score = std::min(distance, kFar) / kFar + std::min(aside, 0.7f);
            score += stands(2.0f, 2) || stands(3.0f, 2) ? 0.6f : 0.0f;
            score += stands(-2.0f, 6) || stands(-3.0f, 6) ? 0.3f : 0.0f;
            if (score <= most
                || std::ranges::any_of(taken, [&](glm::vec3 other) { return glm::distance(other, feet) < kApart; })
                || std::ranges::any_of(_doors, [&](Door const& one) { return one.storey == storey && glm::distance(on_floor(one.middle, storey), feet) < kFromDoors; })
                || !sees(feet, seen))
                continue;
            most = score;
            best = feet;
        }
    return best;
}

std::optional<Building::Post> Building::post_in(Room const& room, glm::vec3 from, std::vector<glm::vec3> const& taken) const
{
    for (Doorway const& door : doors_of(room, from))
        if (auto const feet = angle_on(door, room.low * kCell, room.high * kCell, room.storey, taken))
            return Post{ *feet, door.at };
    return std::nullopt;
}

std::vector<Building::Block> Building::take_loose()
{
    // Only what touched a block that went can be: from there, as far as it
    // takes to find the ground, or something that never breaks and so holds.
    std::vector<glm::ivec3> const gone = std::exchange(_gone, {});
    std::vector<Block> loose;
    std::set<std::size_t> held;
    std::array<glm::ivec3, 6> const sides{ glm::ivec3{ 0, 0, -1 }, glm::ivec3{ 1, 0, 0 }, glm::ivec3{ -1, 0, 0 }, glm::ivec3{ 0, 1, 0 }, glm::ivec3{ 0, -1, 0 }, glm::ivec3{ 0, 0, 1 } };
    for (glm::ivec3 const hole : gone)
        for (glm::ivec3 const side : sides) {
            glm::ivec3 const first = hole + side;
            if (at(first) == Material::None || held.contains(index(first)))
                continue;
            std::set<std::size_t> seen{ index(first) };
            std::vector<glm::ivec3> piece{ first };
            bool holds = false;
            for (std::size_t i = 0; i < piece.size() && !holds; ++i) {
                Material const material = at(piece[i]);
                holds = piece[i].z == 0 || material == Material::Hard || material == Material::Beam || material == Material::Stairs || held.contains(index(piece[i]));
                for (glm::ivec3 const way : sides)
                    if (glm::ivec3 const other = piece[i] + way; at(other) != Material::None && seen.insert(index(other)).second)
                        piece.push_back(other);
            }
            if (holds) {
                held.merge(seen);
                continue;
            }
            for (glm::ivec3 const block : piece) {
                loose.push_back({ block, at(block), finish_at(block) });
                set(block, Material::None);
            }
        }
    _gone.clear();
    return loose;
}

std::vector<int> Building::take_changed()
{
    std::vector<int> chunks;
    // What hangs across two of them is shown with the first.
    for (std::size_t i = 0; i < _changed.size(); ++i)
        if (_changed[i])
            for (std::uint32_t const detail : _by_chunk[i])
                if (_details[detail].whole)
                    _changed[chunk_of(_details[detail].held)] = true;
    for (std::size_t i = 0; i < _changed.size(); ++i)
        if (_changed[i])
            chunks.push_back(static_cast<int>(i));
    _changed.fill(false);
    return chunks;
}

std::vector<Building::Box> Building::boxes(int chunk) const
{
    glm::ivec3 const low{ chunk % kChunksX * kCell, chunk / kChunksX % kChunksY * kCell, chunk / kChunksX / kChunksY * kStorey };
    glm::ivec3 const high = glm::min(low + glm::ivec3{ kCell, kCell, kStorey }, kBlocks);
    glm::ivec3 const size = high - low;
    std::vector<bool> done(static_cast<std::size_t>(size.x * size.y * size.z), false);
    auto const slot = [&](glm::ivec3 block) {
        glm::ivec3 const in = block - low;
        return static_cast<std::size_t>((in.z * size.y + in.y) * size.x + in.x);
    };

    std::vector<Box> result;
    for (int z = low.z; z < high.z; ++z) {
        for (int y = low.y; y < high.y; ++y) {
            for (int x = low.x; x < high.x; ++x) {
                glm::ivec3 const from{ x, y, z };
                Material const material = at(from);
                std::uint8_t const finish = finish_at(from);
                if (material == Material::None || done[slot(from)])
                    continue;
                // As far as it goes along x, then that row along y, then up.
                glm::ivec3 to = from + 1;
                auto const free = [&](glm::ivec3 a, glm::ivec3 b) {
                    for (int k = a.z; k < b.z; ++k)
                        for (int j = a.y; j < b.y; ++j)
                            for (int i = a.x; i < b.x; ++i)
                                if (at({ i, j, k }) != material || finish_at({ i, j, k }) != finish || done[slot({ i, j, k })])
                                    return false;
                    return true;
                };
                for (int axis = 0; axis < 3; ++axis) {
                    while (to[axis] < high[axis]) {
                        glm::ivec3 a = from;
                        glm::ivec3 b = to;
                        a[axis] = to[axis];
                        b[axis] = to[axis] + 1;
                        if (!free(a, b))
                            break;
                        ++to[axis];
                    }
                }
                for (int k = from.z; k < to.z; ++k)
                    for (int j = from.y; j < to.y; ++j)
                        for (int i = from.x; i < to.x; ++i)
                            done[slot({ i, j, k })] = true;
                result.push_back({ from, to - from, material, finish });
            }
        }
    }
    return result;
}

// The blocks a detail goes with, both ends in it.
static std::pair<glm::ivec3, glm::ivec3> holders(Detail const& detail)
{
    if (detail.whole)
        return { detail.held, glm::max(detail.held, detail.held_to) };
    return { glm::ivec3(glm::floor(detail.low / kBlock + 0.001f)) + detail.held, glm::ivec3(glm::ceil(detail.high / kBlock - 0.001f)) - 1 + detail.held };
}

void Building::sort_details()
{
    for (std::uint32_t i = 0; i < _details.size(); ++i) {
        auto const [first, last] = holders(_details[i]);
        glm::ivec3 const low = glm::max(first, glm::ivec3(0)) / glm::ivec3{ kCell, kCell, kStorey };
        glm::ivec3 const high = glm::min(last, kBlocks - 1) / glm::ivec3{ kCell, kCell, kStorey };
        for (int z = low.z; z <= high.z; ++z)
            for (int y = low.y; y <= high.y; ++y)
                for (int x = low.x; x <= high.x; ++x)
                    _by_chunk[static_cast<std::size_t>((z * kChunksY + y) * kChunksX + x)].push_back(i);
    }
}

std::vector<Detail> Building::details(int chunk) const
{
    glm::ivec3 const corner{ chunk % kChunksX * kCell, chunk / kChunksX % kChunksY * kCell, chunk / kChunksX / kChunksY * kStorey };
    glm::ivec3 const end = glm::min(corner + glm::ivec3{ kCell, kCell, kStorey }, kBlocks) - 1;
    std::vector<Detail> left;
    for (std::uint32_t const i : _by_chunk[static_cast<std::size_t>(chunk)]) {
        Detail const& detail = _details[i];
        auto const [first, last] = holders(detail);
        if (detail.whole) {
            bool held = chunk_of(first) == static_cast<std::size_t>(chunk);
            for (int z = first.z; z <= last.z; ++z)
                for (int y = first.y; y <= last.y; ++y)
                    for (int x = first.x; x <= last.x; ++x)
                        held = held && at({ x, y, z }) != Material::None;
            if (held)
                left.push_back(detail);
            continue;
        }
        // What covers a floor goes from a beam with the boards beside it.
        bool const covering = detail.look >= Look::WoodFloor && detail.look <= Look::Ceiling;
        auto const holds = [&](glm::ivec3 block) {
            return at(block) != Material::None && (at(block) != Material::Barricade || detail.look == Look::Batten) && !(covering && at(block) == Material::Beam
                && (at(block + glm::ivec3{ 1, 0, 0 }) == Material::None || at(block - glm::ivec3{ 1, 0, 0 }) == Material::None
                    || at(block + glm::ivec3{ 0, 1, 0 }) == Material::None || at(block - glm::ivec3{ 0, 1, 0 }) == Material::None));
        };
        glm::ivec3 const from = glm::max(first, corner);
        glm::ivec3 const to = glm::min(last, end);
        auto const add = [&](glm::ivec3 a, glm::ivec3 b) {
            Detail part = detail;
            part.low = glm::max(part.low, glm::vec3(a - detail.held) * kBlock);
            part.high = glm::min(part.high, glm::vec3(b + 1 - detail.held) * kBlock);
            left.push_back(part);
        };
        bool all = true;
        for (int z = from.z; z <= to.z; ++z)
            for (int y = from.y; y <= to.y; ++y)
                for (int x = from.x; x <= to.x; ++x)
                    all = all && holds({ x, y, z });
        if (all) {
            add(from, to);
            continue;
        }
        // Row by row.
        for (int z = from.z; z <= to.z; ++z)
            for (int y = from.y; y <= to.y; ++y)
                for (int x = from.x; x <= to.x; ++x) {
                    int const start = x;
                    while (x <= to.x && holds({ x, y, z }))
                        ++x;
                    if (x > start)
                        add({ start, y, z }, { x - 1, y, z });
                }
    }
    return left;
}

}
