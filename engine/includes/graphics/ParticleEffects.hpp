#pragma once

#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>

// Particles ready to use, without any file nor anything else to set up:
//
//     particles::burst(command, point, particles::sparks());
//
// Each function returns a components3d::Particles: change whatever one likes
// in it first.
//
//     auto smoke = particles::smoke(200.0f);      // about that wide
//     smoke.from = renderer::Color(0.2f, 0.5f, 0.2f, 0.6f);
//     smoke.wind = { 40.0f, 0.0f, 0.0f };
//     particles::burst(command, point, smoke);
//
// Those without end (fire, rain) go on an entity like any component:
//
//     reg.emplace_component<components3d::Particles>(torch, particles::fire(30.0f));
//
// Sizes are in world units, whatever those are in the game.
namespace particles {

using components3d::Particles;
using renderer::Color;

// Thrown once from `point`; the entity goes away by itself. `spawner`: an
// ecs::Command, or a registry.
template<typename Spawner>
ecs::entity burst(Spawner& spawner, glm::vec3 point, Particles what)
{
    // No two the same.
    thread_local std::minstd_rand random{ std::random_device{}() };
    what.seed = static_cast<std::uint32_t>(random());
    what.removes = true;
    ecs::Transform transform;
    transform.set_local_position(point);
    return spawner.create_entity(ecs::GlobalTransform{}, std::move(transform), std::move(what));
}

// Lines that fly off along `direction`, fall and go out. `reach`: about how far.
inline Particles sparks(float reach = 100.0f, glm::vec3 direction = { 0.0f, 0.0f, 1.0f })
{
    return { .count = 20, .life = { 0.15f, 0.5f }, .direction = direction, .spread = 0.4f, .speed = { reach, reach * 4.0f }, .drag = 2.5f, .gravity = reach * 7.0f,
        .size = { reach * 0.005f, reach * 0.011f }, .stretch = 0.03f, .from = Color(1.0f, 0.84f, 0.5f), .to = Color(1.0f, 0.35f, 0.05f, 0.0f), .glows = true };
}

// A cloud that spreads and rises, `size` wide.
inline Particles smoke(float size = 100.0f, Color color = Color(0.35f, 0.34f, 0.33f, 0.55f))
{
    return { .shape = Particles::Shape::Soft, .count = 24, .life = { 1.2f, 3.0f }, .box = glm::vec3(size * 0.15f), .spread = 0.6f, .speed = { size * 0.1f, size * 0.9f }, .drag = 2.5f,
        .gravity = -size * 0.1f, .size = { size * 0.25f, size * 0.5f }, .grows = 2.2f, .spin = 30.0f, .from = color, .to = Color(color.r(), color.g(), color.b(), 0.0f) };
}

// A breath of powder along `direction`: a bullet on a wall, a foot on the ground.
inline Particles dust(float size = 40.0f, glm::vec3 direction = { 0.0f, 0.0f, 1.0f }, Color color = Color(0.75f, 0.7f, 0.62f, 0.45f))
{
    return { .shape = Particles::Shape::Soft, .count = 12, .life = { 0.4f, 1.0f }, .direction = direction, .spread = 0.18f, .speed = { size * 0.5f, size * 5.0f }, .drag = 5.0f,
        .gravity = size * 0.3f, .size = { size * 0.15f, size * 0.35f }, .grows = 3.0f, .from = color, .to = Color(color.r(), color.g(), color.b(), 0.0f) };
}

// Small pieces that fall down to `floor`, a height in the world.
inline Particles debris(float reach = 100.0f, Color color = Color(0.5f, 0.45f, 0.4f), float floor = -1e9f)
{
    return { .count = 24, .life = { 0.6f, 1.4f }, .spread = 0.4f, .speed = { reach * 0.8f, reach * 2.5f }, .drag = 0.8f, .gravity = reach * 7.0f, .floor = floor,
        .size = { reach * 0.01f, reach * 0.035f }, .from = color, .to = Color(color.r(), color.g(), color.b(), 0.6f) };
}

// The ball of fire of an explosion. With smoke(), sparks() and debris() in the
// same place, a whole one.
inline Particles blast(float size = 100.0f)
{
    return { .shape = Particles::Shape::Soft, .count = 26, .life = { 0.2f, 0.5f }, .box = glm::vec3(size * 0.1f), .spread = 1.0f, .speed = { size * 0.3f, size * 2.4f }, .drag = 5.0f,
        .gravity = -size * 0.6f, .size = { size * 0.2f, size * 0.4f }, .grows = 2.4f, .from = Color(1.0f, 0.62f, 0.22f, 0.75f), .to = Color(0.9f, 0.16f, 0.02f, 0.0f), .glows = true };
}

// A flame `height` tall, without end: a torch, a camp fire.
inline Particles fire(float height = 50.0f)
{
    return { .shape = Particles::Shape::Soft, .count = 40, .life = { 0.4f, 0.9f }, .over = 0.9f, .looping = true, .box = { height * 0.12f, height * 0.12f, 0.0f }, .spread = 0.02f,
        .speed = { height * 0.7f, height * 1.3f }, .size = { height * 0.25f, height * 0.4f }, .grows = 0.3f, .spin = 60.0f, .from = Color(1.0f, 0.75f, 0.3f, 0.5f),
        .to = Color(0.6f, 0.05f, 0.0f, 0.0f), .middle = Color(1.0f, 0.35f, 0.06f, 0.45f), .middle_at = 0.45f, .glows = true };
}

// Drops over a square `wide` across, falling `height` from the entity, without end.
inline Particles rain(float wide = 1000.0f, float height = 500.0f)
{
    float const speed = height * 1.6f;
    return { .count = 600, .life = { height / speed, height / speed }, .over = height / speed, .looping = true, .box = { wide * 0.5f, wide * 0.5f, 0.0f },
        .direction = { 0.0f, 0.0f, -1.0f }, .spread = 0.0f, .speed = { speed, speed }, .size = { height * 0.002f, height * 0.003f }, .stretch = 0.04f,
        .from = Color(0.7f, 0.78f, 0.9f, 0.45f), .to = Color(0.7f, 0.78f, 0.9f, 0.3f) };
}

}
