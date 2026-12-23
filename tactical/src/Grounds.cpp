// What isn't made of blocks: the street and what stands along it, the edge of the roof,
// the floors and lamps of the rooms.
#include "Level.hpp"
#include <algorithm>
#include <numbers>
#include <random>

namespace tactical {

namespace {

using components3d::CuboidChunk;
using components3d::Surface;
using renderer::Color;

// Half the building, along x, and how deep it is.
constexpr float kHalf = static_cast<float>(kBlocks.x) * kBlock * 0.5f;
constexpr float kDepth = static_cast<float>(kBlocks.y) * kBlock;

Color const kAsphalt = Color::from_rgba8(70, 72, 76);
Color const kPaving = Color::from_rgba8(158, 154, 146);
Color const kCurb = Color::from_rgba8(176, 176, 172);
Color const kPaint = Color::from_rgba8(226, 226, 218);
Color const kMetal = Color::from_rgba8(62, 66, 72);
Color const kGlass = Color::from_rgba8(38, 52, 64);
Color const kTrunk = Color::from_rgba8(98, 72, 52);
Color const kHedge = Color::from_rgba8(58, 98, 48);

// `size`: along x, y and z; standing at `at`.
void box(CuboidChunk& chunk, glm::vec3 at, glm::vec3 size, Color color, float specular = 0.1f, Surface surface = Surface::Flat)
{
    chunk.add({ at, { size.x, size.z, size.y }, color, specular, surface });
}

ecs::entity ground(ecs::registry& reg, glm::vec2 low, glm::vec2 high, float height, Color color, Surface surface, float specular)
{
    ecs::Transform transform = at(glm::vec3((low + high) * 0.5f, height));
    ecs::GlobalTransform global = placed(transform);
    components3d::Plane plane;
    plane.size = high - low;
    plane.color = color;
    plane.surface = surface;
    plane.specular = specular;
    return reg.create_entity(std::move(global), std::move(transform), std::move(plane), components3d::NotOccluding{});
}

// Something that stays there, and stops people and bullets over `half`, up
// from the ground (nothing if 0).
void stand(ecs::registry& reg, glm::vec3 position, float turn, CuboidChunk&& look, glm::vec3 half)
{
    ecs::Transform transform = at(position, glm::angleAxis(turn, glm::vec3(0.0f, 0.0f, 1.0f)));
    ecs::GlobalTransform global = placed(transform);
    ecs::entity const entity = reg.create_entity(std::move(global), std::move(transform), std::move(look));
    if (half.x <= 0.0f)
        return;
    auto& collider = reg.emplace_component<physics::Collider3D>(entity, physics::Collider3D::box(half));
    collider.offset = { 0.0f, 0.0f, half.z };
    collider.channels = channel::kSolid | channel::kDebris | channel::kShot;
}

void tree(ecs::registry& reg, glm::vec2 position, float height, std::mt19937& random)
{
    auto const pick = [&random](float low, float high) { return low + (high - low) * static_cast<float>(random() % 1001u) / 1000.0f; };
    CuboidChunk trunk;
    box(trunk, {}, { 26, 26, height * 0.55f }, kTrunk, 0.0f, Surface::Planks);
    stand(reg, glm::vec3(position, 0.0f), pick(0.0f, 1.5f), std::move(trunk), { 14, 14, height * 0.27f });
    for (int i = 0; i < 6; ++i) {
        float const angle = static_cast<float>(i) * 1.257f + pick(-0.3f, 0.3f);
        float const away = i == 5 ? 0.0f : height * pick(0.12f, 0.2f);
        float const radius = height * (i == 5 ? 0.24f : pick(0.15f, 0.21f));
        ecs::Transform transform = at({ position.x + std::cos(angle) * away, position.y + std::sin(angle) * away,
            height * (i == 5 ? 0.58f : pick(0.42f, 0.56f)) });
        ecs::GlobalTransform global = placed(transform);
        float const light = pick(0.85f, 1.15f);
        Color const leaves = Color::from_rgba8(static_cast<std::uint8_t>(70 * light), static_cast<std::uint8_t>(120 * light), static_cast<std::uint8_t>(52 * light));
        reg.create_entity(std::move(global), std::move(transform), components3d::Sphere3D{ radius, leaves, 0.0f });
    }
}

void car(ecs::registry& reg, glm::vec2 position, float turn, Color color)
{
    Color const rubber = Color::from_rgba8(26, 26, 28);
    CuboidChunk look;
    box(look, { 0, 0, 28 }, { 440, 178, 46 }, color, 1.4f);
    box(look, { 0, 0, 20 }, { 420, 168, 10 }, kMetal);
    box(look, { -14, 0, 74 }, { 232, 156, 50 }, kGlass, 2.0f);
    box(look, { -14, 0, 122 }, { 206, 150, 8 }, color, 1.4f);
    for (float const x : { -128.0f, -18.0f, 98.0f })
        box(look, { x, 0, 74 }, { 10, 158, 49 }, color, 1.4f);
    for (float const x : { -138.0f, 138.0f })
        for (float const y : { -78.0f, 78.0f }) {
            // Round enough: two boxes across each other.
            box(look, { x, y, 0 }, { 40, 22, 64 }, rubber);
            box(look, { x, y, 12 }, { 64, 22, 40 }, rubber);
            box(look, { x, y + (y > 0.0f ? 11.0f : -11.0f), 20 }, { 24, 2, 24 }, kCurb, 1.0f);
        }
    for (float const y : { -62.0f, 62.0f }) {
        box(look, { 220, y, 48 }, { 3, 38, 14 }, Color::from_rgba8(250, 246, 224), 1.5f);
        box(look, { -220, y, 50 }, { 3, 36, 12 }, Color::from_rgba8(180, 28, 28), 1.0f);
    }
    for (float const x : { -221.0f, 221.0f })
        box(look, { x, 0, 34 }, { 2, 52, 11 }, kPaint);
    stand(reg, glm::vec3(position, 0.0f), turn, std::move(look), { 220, 89, 62 });
}

void street_lamp(ecs::registry& reg, glm::vec2 position, float toward)
{
    CuboidChunk look;
    box(look, {}, { 24, 24, 40 }, kMetal);
    box(look, { 0, 0, 40 }, { 11, 11, 500 }, kMetal, 0.5f);
    box(look, { 0, toward * 70, 534 }, { 9, 150, 8 }, kMetal, 0.5f);
    box(look, { 0, toward * 128, 526 }, { 26, 60, 9 }, kPaint, 0.5f);
    stand(reg, glm::vec3(position, 0.0f), 0.0f, std::move(look), { 12, 12, 270 });
}

// Across the street, or far behind: only its size and its windows.
void block_of_flats(ecs::registry& reg, glm::vec2 position, glm::vec3 size, Color color, Surface surface)
{
    CuboidChunk look;
    box(look, {}, size, color, 0.1f, surface);
    box(look, { 0, 0, size.z }, { size.x + 40, size.y + 40, 30 }, kCurb);
    for (float z = 110.0f; z + 170.0f < size.z; z += 300.0f) {
        for (float x = -size.x * 0.5f + 190.0f; x < size.x * 0.5f - 100.0f; x += 300.0f)
            for (float const side : { -1.0f, 1.0f }) {
                box(look, { x, side * size.y * 0.5f, z }, { 130, 8, 150 }, kGlass, 2.0f);
                box(look, { x, side * size.y * 0.5f, z - 10.0f }, { 150, 24, 10 }, kCurb);
            }
        for (float y = -size.y * 0.5f + 190.0f; y < size.y * 0.5f - 100.0f; y += 300.0f)
            for (float const side : { -1.0f, 1.0f })
                box(look, { side * size.x * 0.5f, y, z }, { 8, 130, 150 }, kGlass, 2.0f);
    }
    stand(reg, glm::vec3(position, 0.0f), 0.0f, std::move(look), size * 0.5f);
}

// The edge of the roof, what stands on it, and the grass of the yards.
void add_top(ecs::registry& reg, Building const& building)
{
    constexpr float kSide = static_cast<float>(kCell) * kBlock;
    glm::vec2 const corner = glm::vec2(block_corner({ 0, 0, 0 })) + kBlock * 0.5f;
    float const top = static_cast<float>(building.storeys()) * kStoreyHeight;
    CuboidChunk look;
    for (int y = 0; y < kCellsY; ++y)
        for (int x = 0; x < kCellsX; ++x) {
            glm::vec2 const middle = corner + (glm::vec2(x, y) + 0.5f) * kSide;
            if (!building.covers({ x, y })) {
                ecs::entity const lawn = ground(reg, middle - kSide * 0.5f, middle + kSide * 0.5f, 0.9f, Color::from_rgba8(96, 132, 72), Surface::Grass, 0.0f);
                reg.emplace_component<LevelPiece>(lawn);
                continue;
            }
            for (glm::ivec2 const way : { glm::ivec2{ 1, 0 }, glm::ivec2{ -1, 0 }, glm::ivec2{ 0, 1 }, glm::ivec2{ 0, -1 } })
                if (!building.covers({ x + way.x, y + way.y }))
                    box(look, glm::vec3(middle + glm::vec2(way) * kSide * 0.5f, top - 6.0f), { way.x != 0 ? 40.0f : kSide + 40.0f, way.y != 0 ? 40.0f : kSide + 40.0f, 62.0f }, kCurb, 0.1f, Surface::Concrete);
            if ((x * 7 + y * 5) % 41 == 0) {
                box(look, glm::vec3(middle, top), { 170, 150, 110 }, Color::from_rgba8(170, 174, 176), 0.5f, Surface::Metal);
                box(look, glm::vec3(middle, top + 110.0f), { 120, 110, 8 }, kMetal);
            }
        }
    reg.create_entity(placed(ecs::Transform{}), ecs::Transform{}, std::move(look), LevelPiece{});
}

}

void add_grounds(ecs::registry& reg)
{
    // Always the same one.
    std::mt19937 random(20261223u);

    // In front of the way in, wherever it is; then the street.
    ground(reg, { -kHalf - 160, 0 }, { kHalf + 160, 1100 }, 0.6f, kPaving, Surface::Tiles, 0.2f);
    ground(reg, { -kHalf - 160, -kDepth - 160 }, { kHalf + 160, 0 }, 0.4f, kPaving, Surface::Concrete, 0.1f);
    ground(reg, { -7600, 1100 }, { 7600, 1340 }, 0.6f, kCurb, Surface::Concrete, 0.1f);
    ground(reg, { -7600, 1340 }, { 7600, 2140 }, 0.5f, kAsphalt, Surface::Asphalt, 0.3f);
    ground(reg, { -7600, 2140 }, { 7600, 2380 }, 0.6f, kCurb, Surface::Concrete, 0.1f);
    CuboidChunk marks;
    for (float x = -7400.0f; x < 7400.0f; x += 500.0f)
        box(marks, { x, 1740, 0.6f }, { 240, 12, 0.6f }, kPaint);
    for (float const y : { 1336.0f, 2144.0f })
        box(marks, { 0, y, 0.6f }, { 15200, 16, 5 }, kCurb);
    for (int i = 0; i < 8; ++i)
        box(marks, { 700, 1400.0f + 97.0f * static_cast<float>(i), 0.6f }, { 260, 48, 0.6f }, kPaint);
    stand(reg, {}, 0.0f, std::move(marks), {});

    float const quarter = std::numbers::pi_v<float> * 0.5f;
    car(reg, { -1150, 1450 }, 0.0f, Color::from_rgba8(168, 38, 34));
    car(reg, { -560, 1450 }, 0.02f, Color::from_rgba8(206, 210, 214));
    car(reg, { 1500, 1450 }, 0.0f, Color::from_rgba8(38, 74, 122));
    car(reg, { 2300, 2030 }, 2.0f * quarter, Color::from_rgba8(210, 160, 50));
    car(reg, { -2150, 2030 }, 2.0f * quarter, Color::from_rgba8(52, 56, 60));
    car(reg, { 2320, 300 }, quarter + 0.05f, Color::from_rgba8(226, 226, 222));
    car(reg, { 2640, 320 }, quarter, Color::from_rgba8(74, 104, 84));
    ground(reg, { 1980, -100 }, { 2960, 1100 }, 0.5f, kAsphalt, Surface::Asphalt, 0.3f);

    for (float x = -3300.0f; x <= 3300.0f; x += 1650.0f) {
        street_lamp(reg, { x, 1290 }, 1.0f);
        street_lamp(reg, { x + 800.0f, 2190 }, -1.0f);
    }
    // Low hedges and benches at the edge of the forecourt, ways between them.
    for (float const x : { -1540.0f, -760.0f, 760.0f, 1540.0f }) {
        CuboidChunk hedge;
        box(hedge, {}, { 420, 80, 22 }, kCurb, 0.1f, Surface::Concrete);
        box(hedge, { 0, 0, 22 }, { 400, 60, 66 }, kHedge, 0.0f, Surface::Grass);
        stand(reg, { x, 1030, 0 }, 0.0f, std::move(hedge), { 210, 40, 44 });
    }

    for (glm::vec2 const at : { glm::vec2{ -2450, 700 }, glm::vec2{ -2900, -500 }, glm::vec2{ -2500, -1700 }, glm::vec2{ -3300, -2700 },
             glm::vec2{ 2750, -900 }, glm::vec2{ 2350, -2000 }, glm::vec2{ 3300, -2800 }, glm::vec2{ -1500, -3400 }, glm::vec2{ -300, -3700 },
             glm::vec2{ 1300, -3450 }, glm::vec2{ -3600, 800 }, glm::vec2{ 3700, 700 }, glm::vec2{ -1900, 2620 }, glm::vec2{ 1200, 2640 }, glm::vec2{ 2900, 2620 } })
        tree(reg, at, 520.0f + static_cast<float>(random() % 280u), random);

    // The fence at the back, and the town.
    CuboidChunk fence;
    for (float x = -4200.0f; x <= 4200.0f; x += 300.0f)
        box(fence, { x, 0, 0 }, { 10, 10, 190 }, kMetal);
    for (float const z : { 30.0f, 100.0f, 170.0f })
        box(fence, { 0, 0, z }, { 8400, 5, 8 }, kMetal);
    stand(reg, { 0, -4300, 0 }, 0.0f, std::move(fence), { 4200, 6, 95 });
    Color const brick = Color::from_rgba8(164, 108, 86);
    Color const plaster = Color::from_rgba8(206, 192, 166);
    Color const grey = Color::from_rgba8(150, 154, 158);
    block_of_flats(reg, { -3400, 3500 }, { 1900, 1100, 1500 }, brick, Surface::Brick);
    block_of_flats(reg, { -1350, 3600 }, { 1500, 1200, 1100 }, plaster, Surface::Concrete);
    block_of_flats(reg, { 1500, 3600 }, { 1700, 1200, 1800 }, grey, Surface::Concrete);
    block_of_flats(reg, { 3700, 3500 }, { 1800, 1100, 1200 }, brick, Surface::Brick);
    block_of_flats(reg, { -5300, -900 }, { 1300, 2200, 1500 }, grey, Surface::Concrete);
    block_of_flats(reg, { 5300, -1500 }, { 1300, 2600, 1200 }, plaster, Surface::Concrete);
    block_of_flats(reg, { -1800, -5400 }, { 2400, 1200, 1500 }, plaster, Surface::Concrete);
    block_of_flats(reg, { 1700, -5500 }, { 2100, 1200, 1200 }, brick, Surface::Brick);
}

void add_rooms(ecs::registry& reg, Building const& building)
{
    add_top(reg, building);
    struct Floor {
        Color color;
        Surface surface;
        float specular;
    };
    auto const floor_of = [](RoomKind kind) -> Floor {
        using enum RoomKind;
        switch (kind) {
            case Office:
            case Meeting: return { Color::from_rgba8(172, 126, 82), Surface::Wood, 0.4f };
            case Lounge: return { Color::from_rgba8(134, 92, 62), Surface::Wood, 0.4f };
            case OpenSpace: return { Color::from_rgba8(94, 108, 126), Surface::Carpet, 0.0f };
            case Kitchen: return { Color::from_rgba8(206, 200, 188), Surface::Tiles, 0.6f };
            case Restroom: return { Color::from_rgba8(156, 182, 188), Surface::Tiles, 0.8f };
            case Hall: return { Color::from_rgba8(188, 180, 166), Surface::Tiles, 0.8f };
            case Corridor: return { Color::from_rgba8(158, 152, 142), Surface::Tiles, 0.5f };
            case Servers: return { Color::from_rgba8(120, 126, 134), Surface::Tiles, 0.6f };
            case Storage:
            case Archive:
            case Stairs:
            case Lockers: break;
        }
        return { Color::from_rgba8(138, 136, 130), Surface::Concrete, 0.2f };
    };
    constexpr float kSide = static_cast<float>(kCell) * kBlock;
    glm::vec2 const corner(block_corner({ 0, 0, 0 }));
    for (Building::Room const& room : building.rooms()) {
        glm::vec2 low = corner + glm::vec2(room.low) * kSide + kBlock * 0.5f;
        glm::vec2 high = corner + glm::vec2(room.high) * kSide + kBlock * 0.5f;
        float const base = static_cast<float>(room.storey) * kStoreyHeight;
        // Short of the flights: there, a hole.
        if (room.kind == RoomKind::Stairs)
            for (Building::Stairs const& stairs : building.stairs())
                if (glm::ivec2 const cell = stairs.low / kCell; cell.x >= room.low.x && cell.y >= room.low.y && cell.x < room.high.x && cell.y < room.high.y) {
                    if (stairs.way > 0)
                        high[stairs.along] = corner[stairs.along] + static_cast<float>(stairs.low[stairs.along]) * kBlock;
                    else
                        low[stairs.along] = corner[stairs.along] + static_cast<float>(stairs.high[stairs.along]) * kBlock;
                }
        Floor const floor = floor_of(room.kind);
        ecs::Transform transform = at(glm::vec3((low + high) * 0.5f, base + 1.0f));
        ecs::GlobalTransform global = placed(transform);
        components3d::Plane plane;
        plane.size = high - low;
        plane.color = floor.color;
        plane.surface = floor.surface;
        plane.specular = floor.specular;
        reg.create_entity(std::move(global), std::move(transform), std::move(plane), components3d::NotOccluding{}, LevelPiece{});

        CuboidChunk ceiling;
        box(ceiling, glm::vec3((low + high) * 0.5f, base + kStoreyHeight - kBlock - 2.0f), glm::vec3(high - low, 2.0f), Color::from_rgba8(222, 222, 216), 0.0f, Surface::Tiles);
        reg.create_entity(placed(ecs::Transform{}), ecs::Transform{}, std::move(ceiling), components3d::NotOccluding{}, LevelPiece{});

        // One lamp for every 4 x 4 cells or so, its light right under it.
        glm::ivec2 const count = glm::max((glm::ivec2((high - low) / kSide + 0.5f) + 2) / 4, glm::ivec2(1));
        glm::vec2 const step = (high - low) / glm::vec2(count);
        bool const along_x = step.x >= step.y;
        for (int y = 0; y < count.y; ++y)
            for (int x = 0; x < count.x; ++x) {
                glm::vec2 const middle = low + step * (glm::vec2(x, y) + 0.5f);
                CuboidChunk look;
                glm::vec3 const size = along_x ? glm::vec3{ 150, 34, 5 } : glm::vec3{ 34, 150, 5 };
                box(look, { 0, 0, 52 }, size + glm::vec3(8, 8, 3), kMetal);
                box(look, { 0, 0, 49 }, size, Color::White);
                components3d::Light light;
                light.type = components3d::Light::Type::Point;
                light.color = room.kind == RoomKind::Lounge || room.kind == RoomKind::Meeting ? Color::from_rgba8(255, 214, 160) : Color::from_rgba8(255, 238, 212);
                light.intensity = 2.4f;
                light.range = std::max(step.x, step.y) * 0.5f + 420.0f;
                ecs::Transform hung = at(glm::vec3(middle, base + kStoreyHeight - kBlock - 60.0f));
                ecs::GlobalTransform there = placed(hung);
                reg.create_entity(std::move(there), std::move(hung), std::move(look), std::move(light), Lamp{ .floor = base, .intensity = 2.4f, .range = std::max(step.x, step.y) * 0.5f + 420.0f },
                    components3d::NotOccluding{}, LevelPiece{});
            }
    }
}

}
