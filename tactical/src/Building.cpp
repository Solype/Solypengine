#include "Building.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace tactical {

namespace {

// Along a wall seen from its side `normal`.
glm::ivec3 along_wall(glm::vec3 normal)
{
    return std::abs(normal.x) > 0.5f ? glm::ivec3{ 0, 1, 0 } : glm::ivec3{ 1, 0, 0 };
}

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

Material Building::at(glm::ivec3 block) const
{
    return inside(block) ? _blocks[index(block)] : Material::None;
}

void Building::set(glm::ivec3 block, Material material)
{
    if (!inside(block))
        return;
    Material& there = _blocks[index(block)];
    if (block.z < kWalkHeight && (material == Material::None) != (there == Material::None)) {
        std::uint8_t& count = _in_the_way[static_cast<std::size_t>(block.y * kBlocks.x + block.x)];
        material == Material::None ? --count : ++count;
    }
    there = material;
    _worn[index(block)] = 0;
    _changed[static_cast<std::size_t>(block.y / kCell * kChunksX + block.x / kCell)] = true;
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
        if (Material const material = at(block); material != Material::None)
            return Hit{ block, material, distance, origin + direction * distance, normal };
        int const axis = next.x <= next.y && next.x <= next.z ? 0 : next.y <= next.z ? 1 : 2;
        distance = next[axis];
        next[axis] += each[axis];
        block[axis] += step[axis];
        normal = glm::vec3(0.0f);
        normal[axis] = static_cast<float>(-step[axis]);
    }
    return std::nullopt;
}

Building::Exit Building::through(glm::ivec3 block, glm::vec3 point, glm::vec3 direction)
{
    glm::vec3 const low = block_corner(block);
    float least = std::numeric_limits<float>::infinity();
    glm::vec3 normal{ 0.0f };
    for (int i = 0; i < 3; ++i) {
        if (direction[i] == 0.0f)
            continue;
        float const away = (low[i] + (direction[i] > 0.0f ? kBlock : 0.0f) - point[i]) / direction[i];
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
    std::vector<Block> out;
    for (int z = -punch.reach; z <= punch.reach; ++z)
        for (int i = -punch.reach; i <= punch.reach; ++i) {
            glm::ivec3 const there = block + along * i + glm::ivec3{ 0, 0, z };
            if (i * i + z * z > punch.reach * punch.reach)
                continue;
            if (at(there) == Material::Soft) {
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
    set(block, Material::None);
    return Block{ block, material };
}

std::vector<Building::Block> Building::breach(glm::ivec3 block, glm::vec3 normal)
{
    glm::ivec3 const along = along_wall(normal);
    bool const window = block.z >= kHatchHeight;
    std::vector<Block> out;
    for (int i = -2; i <= 2; ++i)
        for (int z = window ? kWindowFrom : 0; z < (window ? kDoorHeight : kHatchHeight); ++z)
            if (glm::ivec3 const there{ block.x + along.x * i, block.y + along.y * i, z }; blows_up(at(there))) {
                out.push_back({ there, at(there) });
                set(there, Material::None);
            }
    return out;
}

std::vector<Building::Block> Building::smash(glm::ivec3 block, glm::vec3 normal)
{
    glm::ivec3 const up{ 0, 0, 1 };
    glm::ivec3 const along = along_wall(normal);
    std::vector<Block> out;
    for (glm::ivec3 const at : { block, block + along, block - along, block + up, block - up })
        if (auto const taken = shoot_out(at))
            out.push_back(*taken);
    return out;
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

bool Building::walkable(glm::ivec2 block) const
{
    if (block.x < 1 || block.y < 1 || block.x >= kBlocks.x - 1 || block.y >= kBlocks.y - 1)
        return false;
    for (int y = block.y - 1; y <= block.y + 1; ++y)
        for (int x = block.x - 1; x <= block.x + 1; ++x)
            if (_in_the_way[static_cast<std::size_t>(y * kBlocks.x + x)] != 0)
                return false;
    return true;
}

std::vector<glm::vec2> Building::path(glm::vec2 from, glm::vec2 to, std::vector<glm::vec2> const& crates) const
{
    constexpr int kNone = -1;
    constexpr int kNear = 8;
    auto const node = [](glm::ivec2 at) { return static_cast<std::size_t>(at.y * kBlocks.x + at.x); };
    std::vector<bool> taken(_in_the_way.size(), false);
    for (glm::vec2 const crate : crates) {
        glm::ivec2 const at = block_under(crate);
        for (int y = std::max(at.y - 3, 0); y <= std::min(at.y + 3, kBlocks.y - 1); ++y)
            for (int x = std::max(at.x - 3, 0); x <= std::min(at.x + 3, kBlocks.x - 1); ++x)
                taken[node({ x, y })] = true;
    }
    auto const free = [&](glm::ivec2 at) { return walkable(at) && !taken[node(at)]; };
    auto const nearest = [&](glm::vec2 point) {
        glm::ivec2 const middle = block_under(point);
        glm::ivec2 best(kNone);
        int least = std::numeric_limits<int>::max();
        for (int y = -kNear; y <= kNear; ++y)
            for (int x = -kNear; x <= kNear; ++x)
                if (int const away = x * x + y * y; away < least && free(middle + glm::ivec2{ x, y })) {
                    least = away;
                    best = middle + glm::ivec2{ x, y };
                }
        return best;
    };
    glm::ivec2 const start = nearest(from);
    glm::ivec2 const goal = nearest(to);
    if (start.x == kNone || goal.x == kNone)
        return {};

    // A*, 10 to the side, 14 across, never through a corner.
    auto const left = [goal](glm::ivec2 at) {
        glm::ivec2 const away = glm::abs(goal - at);
        return 10 * std::max(away.x, away.y) + 4 * std::min(away.x, away.y);
    };
    std::vector<int> cost(_in_the_way.size(), std::numeric_limits<int>::max());
    std::vector<int> before(_in_the_way.size(), kNone);
    using Next = std::pair<int, int>; // what it costs in all, at least, and where
    std::priority_queue<Next, std::vector<Next>, std::greater<>> next;
    cost[node(start)] = 0;
    next.emplace(left(start), static_cast<int>(node(start)));
    while (!next.empty()) {
        auto const [total, index] = next.top();
        next.pop();
        glm::ivec2 const at{ index % kBlocks.x, index / kBlocks.x };
        if (at == goal)
            break;
        if (total > cost[node(at)] + left(at))
            continue;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                glm::ivec2 const other = at + glm::ivec2{ x, y };
                if ((x == 0 && y == 0) || !free(other) || !free({ other.x, at.y }) || !free({ at.x, other.y }))
                    continue;
                int const there = cost[node(at)] + (x != 0 && y != 0 ? 14 : 10);
                if (there >= cost[node(other)])
                    continue;
                cost[node(other)] = there;
                before[node(other)] = index;
                next.emplace(there + left(other), static_cast<int>(node(other)));
            }
    }
    if (start != goal && before[node(goal)] == kNone)
        return {};

    // From the goal back, only where it has to turn.
    auto const straight = [&](glm::ivec2 a, glm::ivec2 b) {
        // Every block the line touches, even by a corner.
        glm::ivec2 const away = glm::abs(b - a);
        int const along = away.x >= away.y ? 0 : 1;
        int const across = 1 - along;
        if (a[along] > b[along])
            std::swap(a, b);
        float const slope = static_cast<float>(b[across] - a[across]) / static_cast<float>(std::max(away[along], 1));
        for (int i = 0; i <= away[along]; ++i) {
            float const middle = static_cast<float>(a[across]) + slope * static_cast<float>(i);
            float const half = std::abs(slope) * 0.5f + 0.01f;
            for (int side = static_cast<int>(std::lround(middle - half)); side <= static_cast<int>(std::lround(middle + half)); ++side) {
                glm::ivec2 at;
                at[along] = a[along] + i;
                at[across] = side;
                if (!free(at))
                    return false;
            }
        }
        return true;
    };
    std::vector<glm::vec2> points{ glm::vec2(on_floor(goal)) };
    glm::ivec2 turn = goal;
    glm::ivec2 last = goal;
    for (int index = before[node(goal)]; index != kNone; index = before[static_cast<std::size_t>(index)]) {
        glm::ivec2 const at{ index % kBlocks.x, index / kBlocks.x };
        if (!straight(turn, at)) {
            points.push_back(glm::vec2(on_floor(last)));
            turn = last;
        }
        last = at;
    }
    if (last != goal)
        points.push_back(glm::vec2(on_floor(last)));
    return points;
}

std::vector<Building::Block> Building::take_loose()
{
    std::vector<bool> held(_blocks.size(), false);
    std::vector<glm::ivec3> to_visit;
    auto const visit = [&](glm::ivec3 block) {
        if (at(block) == Material::None || held[index(block)])
            return;
        held[index(block)] = true;
        to_visit.push_back(block);
    };
    for (int y = 0; y < kBlocks.y; ++y)
        for (int x = 0; x < kBlocks.x; ++x)
            visit({ x, y, 0 });
    while (!to_visit.empty()) {
        glm::ivec3 const block = to_visit.back();
        to_visit.pop_back();
        for (int axis = 0; axis < 3; ++axis) {
            for (int const side : { -1, 1 }) {
                glm::ivec3 other = block;
                other[axis] += side;
                visit(other);
            }
        }
    }

    std::vector<Block> loose;
    for (int z = 1; z < kBlocks.z; ++z)
        for (int y = 0; y < kBlocks.y; ++y)
            for (int x = 0; x < kBlocks.x; ++x)
                if (Material const material = at({ x, y, z }); material != Material::None && !held[index({ x, y, z })])
                    loose.push_back({ { x, y, z }, material });
    for (Block const& block : loose)
        set(block.at, Material::None);
    return loose;
}

std::vector<int> Building::take_changed()
{
    std::vector<int> chunks;
    for (std::size_t i = 0; i < _changed.size(); ++i)
        if (_changed[i])
            chunks.push_back(static_cast<int>(i));
    _changed.fill(false);
    return chunks;
}

std::vector<Building::Box> Building::boxes(int chunk) const
{
    glm::ivec3 const low{ chunk % kChunksX * kCell, chunk / kChunksX * kCell, 0 };
    glm::ivec3 const high = glm::min(low + glm::ivec3{ kCell, kCell, kBlocks.z }, kBlocks);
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
                if (material == Material::None || done[slot(from)])
                    continue;
                // As far as it goes along x, then that row along y, then up.
                glm::ivec3 to = from + 1;
                auto const free = [&](glm::ivec3 a, glm::ivec3 b) {
                    for (int k = a.z; k < b.z; ++k)
                        for (int j = a.y; j < b.y; ++j)
                            for (int i = a.x; i < b.x; ++i)
                                if (at({ i, j, k }) != material || done[slot({ i, j, k })])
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
                result.push_back({ from, to - from, material });
            }
        }
    }
    return result;
}

// The blocks a detail goes with, both ends in it.
static std::pair<glm::ivec3, glm::ivec3> holders(Detail const& detail)
{
    if (detail.whole)
        return { detail.held, detail.held };
    return { glm::ivec3(glm::floor(detail.low / kBlock + 0.001f)) + detail.held, glm::ivec3(glm::ceil(detail.high / kBlock - 0.001f)) - 1 + detail.held };
}

void Building::sort_details()
{
    for (std::uint32_t i = 0; i < _details.size(); ++i) {
        auto const [first, last] = holders(_details[i]);
        glm::ivec3 const low = glm::max(first, glm::ivec3(0)) / kCell;
        glm::ivec3 const high = glm::min(last, kBlocks - 1) / kCell;
        for (int y = low.y; y <= high.y; ++y)
            for (int x = low.x; x <= high.x; ++x)
                _by_chunk[static_cast<std::size_t>(y * kChunksX + x)].push_back(i);
    }
}

std::vector<Detail> Building::details(int chunk) const
{
    glm::ivec3 const corner{ chunk % kChunksX * kCell, chunk / kChunksX * kCell, 0 };
    glm::ivec3 const end = glm::min(corner + glm::ivec3{ kCell, kCell, kBlocks.z }, kBlocks) - 1;
    std::vector<Detail> left;
    for (std::uint32_t const i : _by_chunk[static_cast<std::size_t>(chunk)]) {
        Detail const& detail = _details[i];
        auto const [first, last] = holders(detail);
        if (detail.whole) {
            if (at(detail.held) != Material::None)
                left.push_back(detail);
            continue;
        }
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
                    all = all && at({ x, y, z }) != Material::None;
        if (all) {
            add(from, to);
            continue;
        }
        // Row by row.
        for (int z = from.z; z <= to.z; ++z)
            for (int y = from.y; y <= to.y; ++y)
                for (int x = from.x; x <= to.x; ++x) {
                    int const start = x;
                    while (x <= to.x && at({ x, y, z }) != Material::None)
                        ++x;
                    if (x > start)
                        add({ start, y, z }, { x - 1, y, z });
                }
    }
    return left;
}

}
