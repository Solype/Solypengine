#include "Building.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>

namespace tactical {

namespace {

constexpr int kMinRoom = 2;
constexpr int kMaxRoom = 4;
constexpr int kWindowFrom = 4;
constexpr std::size_t kMaxTargets = 10;

// Cuts the building in two with a wall, then each half, until what is left
// is a room. The wall has a doorway between its halves, so all of it can be
// walked through; the walls built later end on the cells' sides, where there
// is never one.
struct Builder {
    Building& building;
    std::mt19937& random;
    std::vector<Building::Room>& rooms;

    int below(int count) { return static_cast<int>(random() % static_cast<std::uint32_t>(count)); }

    // Wall `line` (in cells), over the cells [from, to) along it.
    void wall(bool along_x, int line, int from, int to, Material material)
    {
        for (int i = from * kCell + 1; i < to * kCell; ++i)
            for (int z = 0; z < kBlocks.z; ++z)
                building.set(block(along_x, line, i, z), material);
    }
    void open(bool along_x, int line, int cell, int bottom)
    {
        for (int i = kDoorFrom; i <= kDoorTo; ++i)
            for (int z = bottom; z < kDoorHeight; ++z)
                building.set(block(along_x, line, cell * kCell + i, z), Material::None);
    }
    static glm::ivec3 block(bool along_x, int line, int i, int z)
    {
        return along_x ? glm::ivec3{ i, line * kCell, z } : glm::ivec3{ line * kCell, i, z };
    }

    void split(Building::Room area)
    {
        glm::ivec2 const size = area.high - area.low;
        if (size.x <= kMaxRoom && size.y <= kMaxRoom && (size.x * size.y <= 6 || below(3) == 0)) {
            rooms.push_back(area);
            return;
        }
        bool const can_x = size.x >= 2 * kMinRoom;
        bool const can_y = size.y >= 2 * kMinRoom;
        if (!can_x && !can_y) {
            rooms.push_back(area);
            return;
        }
        // Across the longer side.
        bool const cut_x = can_x && (!can_y || size.x > size.y || (size.x == size.y && below(2) == 0));
        int const axis = cut_x ? 0 : 1;
        int const line = area.low[axis] + kMinRoom + below(size[axis] - 2 * kMinRoom + 1);
        int const from = area.low[1 - axis];
        int const to = area.high[1 - axis];
        wall(!cut_x, line, from, to, below(3) == 0 ? Material::Hard : Material::Soft);
        open(!cut_x, line, from + below(to - from), 0);
        if (to - from >= 6)
            open(!cut_x, line, from + below(to - from), 0);

        Building::Room first = area;
        Building::Room second = area;
        first.high[axis] = line;
        second.low[axis] = line;
        split(first);
        split(second);
    }
};

}

Building::Building(std::uint32_t seed) : Building()
{
    // Its output is set by the standard, unlike the distributions'.
    std::mt19937 random(seed);
    Builder builder{ *this, random, _rooms };

    // Around: hard, with windows and a few panels to blow up.
    for (bool const along_x : { true, false }) {
        int const cells = along_x ? kCellsX : kCellsY;
        for (int const line : { 0, along_x ? kCellsY : kCellsX }) {
            for (int z = 0; z < kBlocks.z; ++z)
                for (int cell = 0; cell <= cells; ++cell)
                    set(Builder::block(along_x, line, cell * kCell, z), Material::Hard);
            for (int cell = 0; cell < cells; ++cell) {
                int const kind = builder.below(5);
                builder.wall(along_x, line, cell, cell + 1, kind == 0 ? Material::Soft : Material::Hard);
                if (kind == 1)
                    builder.open(along_x, line, cell, kWindowFrom);
            }
        }
    }
    _entrance = 1 + builder.below(kCellsX - 2);
    builder.open(true, kCellsY, _entrance, 0);
    builder.open(true, 0, 1 + builder.below(kCellsX - 2), 0);

    builder.split({ { 0, 0 }, { kCellsX, kCellsY } });

    for (Room const& room : _rooms) {
        glm::ivec2 const size = room.high - room.low;
        auto const cell = [&] {
            int const x = room.low.x + builder.below(size.x);
            int const y = room.low.y + builder.below(size.y);
            return glm::ivec2{ x, y };
        };
        glm::ivec2 const target = cell();
        // Not right behind the way in.
        if (_targets.size() < kMaxTargets && target != glm::ivec2{ _entrance, kCellsY - 1 }) {
            int const turn = builder.below(8);
            _targets.push_back({ target, turn });
        }
        glm::ivec2 const crate = cell();
        if (size.x * size.y >= 6 && crate != target && crate != glm::ivec2{ _entrance, kCellsY - 1 })
            _crates.push_back(crate);
    }
    _changed.fill(true);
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
    _blocks[index(block)] = material;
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

std::optional<Building::Block> Building::shoot_out(glm::ivec3 block)
{
    if (at(block) != Material::Soft)
        return std::nullopt;
    set(block, Material::None);
    return Block{ block, Material::Soft };
}

std::vector<Building::Block> Building::breach(glm::ivec3 block, glm::vec3 normal)
{
    glm::ivec3 const along = std::abs(normal.x) > 0.5f ? glm::ivec3{ 0, 1, 0 } : glm::ivec3{ 1, 0, 0 };
    std::vector<Block> out;
    for (int i = -2; i <= 2; ++i)
        for (int z = 0; z < kDoorHeight; ++z)
            if (auto const taken = shoot_out({ block.x + along.x * i, block.y + along.y * i, z }))
                out.push_back(*taken);
    return out;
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

}
