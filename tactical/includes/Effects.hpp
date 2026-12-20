#pragma once

#include "Level.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include <algorithm>
#include <random>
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

inline renderer::Color color_of(Material material)
{
    return material == Material::Hard ? renderer::Color::from_rgba8(96, 104, 116) : renderer::Color::from_rgba8(206, 188, 156);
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
            throw_piece(spawner, block_center(blocks[i].at) + random_in_cube(kBlock * 0.25f), size, color_of(blocks[i].material),
                direction * speed * random_between(0.4f, 1.0f) + random_in_cube(speed * 0.35f), random_between(2.0f, 4.0f));
}

// A dark spot where a bullet stopped.
template<typename Spawner>
void leave_mark(Spawner& spawner, glm::vec3 point, glm::vec3 normal)
{
    ecs::Transform transform = at(point - glm::vec3(0.0f, 0.0f, 2.0f));
    ecs::GlobalTransform global = placed(transform);
    // Sizes in the render's axes: y up.
    glm::vec3 const flat = glm::mix(glm::vec3(4.0f), glm::vec3(0.6f), glm::abs(glm::vec3(normal.x, normal.z, normal.y)));
    spawner.create_entity(std::move(global), std::move(transform),
        components3d::Cuboid{ flat, renderer::Color::from_rgba8(25, 25, 28), 0.0f }, Lifetime{ .left = 20.0f }, LevelPiece{},
        components3d::NotOccluding{});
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
