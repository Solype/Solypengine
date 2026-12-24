#pragma once

#include "Level.hpp"
#include "audio/SoundQueue.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <numbers>
#include <vector>

// What flies off, sparks and marks: for the eyes only. `spawner`: an
// ecs::Command or a registry.
namespace tactical {

inline std::mt19937& effects_random()
{
    thread_local std::mt19937 random{ std::random_device{}() };
    return random;
}
inline float random_between(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(effects_random());
}
inline glm::vec3 random_in_cube(float half)
{
    return { random_between(-half, half), random_between(-half, half), random_between(-half, half) };
}

inline components3d::Surface surface_of(Material material)
{
    switch (material) {
        case Material::Soft: return components3d::Surface::Brick;
        case Material::Floor:
        case Material::Barricade:
        case Material::Hatch: return components3d::Surface::Planks;
        case Material::Wood: return components3d::Surface::Wood;
        case Material::Fabric: return components3d::Surface::Fabric;
        case Material::Beam:
        case Material::Reinforced:
        case Material::Metal: return components3d::Surface::Metal;
        case Material::Hard:
        case Material::Stairs: return components3d::Surface::Concrete;
        case Material::Ceramic:
        case Material::None: break;
    }
    return components3d::Surface::Flat;
}

// A wall is known by its surface: brick breaks, concrete doesn't, metal plates
// take a charge. Its finish only changes the color.
inline renderer::Color color_of(Material material, std::uint8_t finish = 0)
{
    using renderer::Color;
    static std::array<Color, 4> const brick{ Color::from_rgba8(176, 112, 88), Color::from_rgba8(204, 196, 182), Color::from_rgba8(190, 152, 104), Color::from_rgba8(128, 86, 76) };
    static std::array<Color, 4> const concrete{ Color::from_rgba8(124, 132, 142), Color::from_rgba8(182, 172, 154), Color::from_rgba8(122, 142, 130), Color::from_rgba8(108, 122, 144) };
    static std::array<Color, 4> const plates{ Color::from_rgba8(150, 128, 92), Color::from_rgba8(132, 120, 74), Color::from_rgba8(144, 106, 78), Color::from_rgba8(164, 144, 108) };
    switch (material) {
        case Material::Stairs: return concrete[0];
        case Material::Hard: return concrete[finish % 4];
        case Material::Reinforced: return plates[finish % 4];
        case Material::Floor: return Color::from_rgba8(142, 104, 68);
        case Material::Hatch: return Color::from_rgba8(176, 122, 62);
        case Material::Barricade: return Color::from_rgba8(206, 160, 98);
        case Material::Beam: return Color::from_rgba8(92, 96, 104);
        case Material::Wood: return renderer::Color::from_rgba8(166, 116, 70);
        case Material::Fabric: return renderer::Color::from_rgba8(66, 108, 142);
        case Material::Ceramic: return renderer::Color::from_rgba8(232, 234, 236);
        case Material::Metal: return renderer::Color::from_rgba8(78, 88, 102);
        case Material::None:
        case Material::Soft: break;
    }
    return brick[finish % 4];
}

// Of a Building's Detail.
struct Paint {
    renderer::Color color;
    float specular = 0.2f;
    components3d::Surface surface = components3d::Surface::Flat;
};
inline Paint paint_of(Look look)
{
    using components3d::Surface;
    auto const rgb = [](int r, int g, int b) { return renderer::Color::from_rgba8(static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b)); };
    switch (look) {
        case Look::Batten: return { rgb(132, 88, 48), 0.1f, Surface::Wood };
        case Look::Oak: return { rgb(196, 152, 104), 0.3f, Surface::Wood };
        case Look::Walnut: return { rgb(116, 76, 50), 0.35f, Surface::Wood };
        case Look::White: return { rgb(226, 226, 222), 0.4f };
        case Look::Grey: return { rgb(150, 154, 158), 0.3f };
        case Look::Dark: return { rgb(52, 54, 58), 0.4f };
        case Look::Black: return { rgb(24, 25, 28), 0.6f };
        case Look::Steel: return { rgb(148, 156, 164), 0.8f };
        case Look::Chrome: return { rgb(206, 210, 214), 1.5f };
        case Look::Blue: return { rgb(62, 98, 138), 0.0f, Surface::Fabric };
        case Look::Teal: return { rgb(58, 122, 122), 0.1f };
        case Look::Charcoal: return { rgb(66, 70, 78), 0.0f, Surface::Fabric };
        case Look::Orange: return { rgb(222, 122, 48), 0.1f };
        case Look::Screen: return { rgb(96, 168, 230), 1.0f };
        case Look::Green: return { rgb(80, 255, 120), 1.0f };
        case Look::Azure: return { rgb(110, 176, 236), 0.4f };
        case Look::Paper: return { rgb(244, 242, 234), 0.0f };
        case Look::Stone: return { rgb(92, 94, 100), 1.0f };
        case Look::Porcelain: return { rgb(240, 242, 244), 1.2f };
        case Look::Mirror: return { rgb(178, 200, 212), 2.0f };
        case Look::BookRed: return { rgb(158, 48, 44), 0.1f };
        case Look::BookBlue: return { rgb(44, 78, 130), 0.1f };
        case Look::BookGreen: return { rgb(62, 118, 74), 0.1f };
        case Look::BookYellow: return { rgb(214, 172, 66), 0.1f };
        case Look::BookCream: return { rgb(222, 206, 172), 0.1f };
        case Look::BookBrown: return { rgb(110, 76, 56), 0.1f };
        case Look::Cardboard: return { rgb(184, 142, 96), 0.0f };
        case Look::Leaf: return { rgb(66, 128, 58), 0.1f };
        case Look::Clay: return { rgb(178, 98, 66), 0.1f };
        case Look::Red: return { rgb(198, 40, 36), 0.6f };
        case Look::Trim: return { rgb(92, 66, 48), 0.3f };
        case Look::Skirting: return { rgb(58, 60, 66), 0.3f };
        case Look::Step: return { rgb(150, 148, 142), 0.2f, Surface::Concrete };
        case Look::TilePanel: return { rgb(222, 226, 222), 0.8f, Surface::Tiles };
        case Look::BlueTilePanel: return { rgb(126, 164, 172), 0.8f, Surface::Tiles };
        case Look::WoodPanel: return { rgb(150, 106, 70), 0.3f, Surface::Planks };
        case Look::WoodFloor: return { rgb(172, 126, 82), 0.4f, Surface::Wood };
        case Look::DarkFloor: return { rgb(134, 92, 62), 0.4f, Surface::Wood };
        case Look::CarpetFloor: return { rgb(94, 108, 126), 0.0f, Surface::Carpet };
        case Look::KitchenFloor: return { rgb(206, 200, 188), 0.6f, Surface::Tiles };
        case Look::RestroomFloor: return { rgb(156, 182, 188), 0.8f, Surface::Tiles };
        case Look::HallFloor: return { rgb(188, 180, 166), 0.8f, Surface::Tiles };
        case Look::CorridorFloor: return { rgb(158, 152, 142), 0.5f, Surface::Tiles };
        case Look::ServerFloor: return { rgb(120, 126, 134), 0.6f, Surface::Tiles };
        case Look::BareFloor: return { rgb(138, 136, 130), 0.2f, Surface::Concrete };
        case Look::Ceiling: return { rgb(222, 222, 216), 0.0f, Surface::Tiles };
        case Look::Trapdoor: return { rgb(196, 134, 62), 0.3f, Surface::Planks };
        case Look::kCount: break;
    }
    return { rgb(255, 0, 255) };
}

template<typename Spawner>
void throw_piece(Spawner& spawner, glm::vec3 center, float size, renderer::Color color, glm::vec3 velocity, float lifetime)
{
    ecs::Transform transform = at(center - glm::vec3(0.0f, 0.0f, size * 0.5f));
    // A ball, for the physics: one contact each instead of four.
    physics::Collider3D collider = physics::Collider3D::sphere(size * 0.5f);
    collider.offset = { 0.0f, 0.0f, size * 0.5f };
    collider.channels = channel::kDebris;
    collider.friction = 0.8f;
    physics::RigidBody3D body;
    body.mass = 0.2f;
    body.linear_velocity = velocity;
    body.angular_velocity = random_in_cube(8.0f);
    body.angular_damping = 4.0f; // it doesn't roll away
    ecs::GlobalTransform global = placed(transform);
    spawner.create_entity(std::move(global), std::move(transform), components3d::Cuboid{ glm::vec3(size), color, 0.0f },
        std::move(collider), std::move(body), Lifetime{ .left = lifetime }, LevelPiece{}, components3d::NotOccluding{});
}

// Blocks taken out of a wall: in pieces, pushed along `direction`. Fewer
// pieces for each when there are many.
template<typename Spawner>
void throw_blocks(Spawner& spawner, std::vector<Building::Block> const& blocks, glm::vec3 direction, float speed)
{
    int const each = blocks.size() > 12 ? 1 : 4;
    float const size = each == 1 ? kBlock * 0.6f : kBlock * 0.35f;
    // No more than the physics takes without slowing down.
    std::size_t const skip = blocks.size() / 60 + 1;
    for (std::size_t i = 0; i < blocks.size(); i += skip)
        for (int k = 0; k < each; ++k)
            throw_piece(spawner, block_center(blocks[i].at) + random_in_cube(kBlock * 0.25f), size, color_of(blocks[i].material, blocks[i].finish),
                direction * speed * random_between(0.4f, 1.0f) + random_in_cube(speed * 0.35f), random_between(2.0f, 4.0f));
}

// Blocks just taken out of the building: shown here, and to the clients.
template<typename Spawner>
void fly_off(Spawner& spawner, Level& level, std::vector<Building::Block> const& blocks, glm::vec3 direction, float speed)
{
    if (blocks.empty())
        return;
    throw_blocks(spawner, blocks, direction, speed);
    if (level.mode != net::Mode::Server)
        return;
    Broken broken{ .round = level.round, .by = level.by, .direction = direction, .speed = speed, .blocks = {} };
    for (Building::Block const& block : blocks) {
        broken.blocks.push_back(block.at);
        level.gone.push_back(block.at);
    }
    level.broken.push_back(std::move(broken));
}
// What nothing holds any more comes down.
template<typename Spawner>
void collapse(Spawner& spawner, Level& level)
{
    fly_off(spawner, level, level.building.take_loose(), { 0.0f, 0.0f, -1.0f }, 60.0f);
}

// A dark spot where a bullet stopped, or went through.
template<typename Spawner>
void leave_mark(Spawner& spawner, Level const& level, glm::vec3 point, glm::vec3 normal)
{
    Mark mark;
    if (glm::ivec3 const block = block_behind(point, normal); level.building.at(block) != Material::None)
        mark.block = block;
    // Its bottom face is there; over what covers the floors.
    ecs::Transform transform = at(point + glm::vec3(0.0f, 0.0f, normal.z > 0.5f ? 1.0f : normal.z < -0.5f ? -2.6f : -2.0f));
    ecs::GlobalTransform global = placed(transform);
    // Sizes in the render's axes: y up.
    glm::vec3 const flat = glm::mix(glm::vec3(4.0f), glm::vec3(0.6f), glm::abs(glm::vec3(normal.x, normal.z, normal.y)));
    spawner.create_entity(std::move(global), std::move(transform),
        components3d::Cuboid{ flat, renderer::Color::from_rgba8(25, 25, 28), 0.0f }, Lifetime{ .left = 20.0f }, LevelPiece{},
        components3d::NotOccluding{}, std::move(mark));
}
// On the far side of a block it went through, unless another is there.
template<typename Spawner>
void leave_exit(Spawner& spawner, Level const& level, glm::ivec3 block, Building::Exit const& exit)
{
    if (level.building.at(block + glm::ivec3(exit.normal)) == Material::None)
        leave_mark(spawner, level, exit.point, exit.normal);
}

// A bullet on a wall: takes out what breaks and lets what it held fall.
// False: the block it hit holds.
template<typename Spawner>
bool break_block(Spawner& spawner, Level& level, Building::Hit const& hit, glm::vec3 direction, Punch punch)
{
    auto const blocks = level.building.shoot(hit.block, hit.normal, punch);
    if (blocks.empty())
        return false;
    fly_off(spawner, level, blocks, direction, 260.0f);
    collapse(spawner, level);
    return level.building.at(hit.block) == Material::None;
}

// The way of a bullet, for an instant.
template<typename Spawner>
void tracer(Spawner& spawner, glm::vec3 from, glm::vec3 direction, float length)
{
    ecs::Transform transform = at(from + direction * length * 0.5f,
        glm::angleAxis(std::atan2(direction.y, direction.x) + std::numbers::pi_v<float> / 2.0f, glm::vec3(0.0f, 0.0f, 1.0f))
            * glm::angleAxis(-std::asin(std::clamp(direction.z, -1.0f, 1.0f)), glm::vec3(1.0f, 0.0f, 0.0f)));
    ecs::GlobalTransform global = placed(transform);
    spawner.create_entity(std::move(global), std::move(transform),
        components3d::Cuboid{ { 1.2f, 1.2f, length }, renderer::Color::from_rgba8(255, 214, 120), 0.0f }, Lifetime{ .left = 0.05f },
        LevelPiece{}, components3d::NotOccluding{});
}

// As heard from where the player is: muffled by the walls in between.
template<typename Accessor>
void play_at(Accessor& sys, Level const& level, renderer::AssetId sound, glm::vec3 point, float volume, float reach)
{
    auto sounds = sys.template resource<audio::SoundQueue>();
    if (!sounds.is_valid() || level.headless)
        return;
    glm::vec3 const ear = level.ear;
    glm::vec3 const way = point - ear;
    // Short of what made the sound, which may be on a wall.
    bool const muffled = level.building.trace(ear, way, glm::length(way) - kBlock).has_value();
    sounds->play(sound, point, { .volume = volume, .pitch = random_between(0.94f, 1.06f), .min_distance = 250.0f,
        .max_distance = reach, .occlusion = muffled ? 0.55f : 0.0f });
}

// A player, by an enemy or another player. The server's to say.
template<typename Accessor>
void wound(Accessor& sys, Level const& level, ecs::entity player, Health& health, float amount, glm::vec3 from)
{
    health.from = from;
    health.left = std::max(health.left - amount * health.armor, 0.0f);
    health.hurt = 1.0f;
    if (auto sounds = sys.template resource<audio::SoundQueue>(); sounds.is_valid() && player == level.player)
        sounds->play(level.sounds.hurt, { .volume = 0.8f, .pitch = random_between(0.95f, 1.05f) });
}

inline void sparks(auto& spawner, glm::vec3 point, glm::vec3 normal)
{
    for (int i = 0; i < 4; ++i)
        throw_piece(spawner, point, 2.5f, renderer::Color::from_rgba8(255, 190, 80), normal * 150.0f + random_in_cube(120.0f), 0.5f);
}

// A short light.
template<typename Spawner>
void flash(Spawner& spawner, glm::vec3 point, float range, float lifetime)
{
    ecs::Transform transform = at(point);
    ecs::GlobalTransform global = placed(transform);
    components3d::Light light;
    light.type = components3d::Light::Type::Point;
    light.color = renderer::Color::from_rgba8(255, 196, 110);
    light.intensity = 2.0f;
    light.range = range;
    spawner.create_entity(std::move(global), std::move(transform), std::move(light), Lifetime{ .left = lifetime }, LevelPiece{});
}

}
