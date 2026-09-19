#include "DemoGame.hpp"
#include "DemoCollisionSystem.hpp"
#include "DemoMovementSystem.hpp"
#include "DemoSoundSystem.hpp"
#include "audio/AudioSource.hpp"
#include "audio/MusicSource.hpp"
#include "ecs/Entity.hpp"
#include "graphics/AssetStore.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"
#include <memory>

void DemoGame::on_init(ecs::registry& reg)
{
    ecs::entity child1 = reg.create_entity();
    ecs::entity parent = reg.create_entity();

    reg.emplace_component<ecs::GlobalTransform>(parent);
    reg.emplace_component<ecs::GlobalTransform>(child1);
    reg.get_components<ecs::GlobalTransform>()[child1]->_parent = parent;

    reg.emplace_component<ecs::Transform>(parent);
    reg.emplace_component<ecs::Transform>(child1);
    reg.get_components<ecs::Transform>()[parent]->set_local_position({100.f, 100.f, 100.f});
    reg.get_components<ecs::Transform>()[child1]->set_local_position({60.f, 0.f, 0.f});

    reg.emplace_component<components2d::Circle>(child1, 8, renderer::Color::Green);
    reg.emplace_component<components2d::Circle>(parent, 10, renderer::Color::Red);

    reg.emplace_component<physics::Collider2D>(child1).half_extents = {8.f, 8.f};
    reg.emplace_component<physics::Collider2D>(parent).half_extents = {10.f, 10.f};
    reg.systems().add_system(std::make_unique<DemoCollisionSystem>());

    // Camera — replaces the removed third ball, driven by the same keys
    // (I/J/K/L) it used to move on.
    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera);
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components2d::Camera2D>(camera).active = true;

    reg.systems().add_system(std::make_unique<DemoMovementSystem>(parent, child1, camera));

    ecs::entity sound_entity = reg.create_entity();
    reg.emplace_component<audio::AudioSource>(sound_entity);
    reg.systems().add_system(std::make_unique<DemoSoundSystem>(sound_entity));

    ecs::entity music_entity = reg.create_entity();
    auto &music = reg.emplace_component<audio::MusicSource>(music_entity);
    auto store = reg.resource<assets::AssetStore>();
    if (store.is_valid()) {
        // register_asset<T>(Args&&...) is a .cpp-only template, explicitly
        // instantiated only for `const std::string&` — a raw string
        // literal deduces a different (never-instantiated) Args and fails
        // to link, so go through an actual const std::string.
        const std::string music_path = "./games/grand_project-wonders-of-the-earth-550792.mp3";
        music.music = store->register_asset<assets::MusicAsset>(music_path);
    }
    music.looping = true;
    music.play_requested = true;
}
