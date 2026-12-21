#include "Building.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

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
            if (auto const taken = shoot_out({ block.x + along.x * i, block.y + along.y * i, z }))
                out.push_back(*taken);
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
