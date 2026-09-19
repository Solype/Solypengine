#include "DemoGame.hpp"
#include "DemoMovementSystem.hpp"
#include "DemoSoundSystem.hpp"
#include "audio/AudioSource.hpp"
#include "audio/MusicSource.hpp"
#include "ecs/Entity.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include <memory>

void DemoGame::on_init(ecs::registry& reg)
{
    ecs::entity child1 = reg.create_entity();
    ecs::entity child2 = reg.create_entity();
    ecs::entity parent = reg.create_entity();

    reg.emplace_component<ecs::GlobalTransform>(parent);
    reg.emplace_component<ecs::GlobalTransform>(child1);
    reg.emplace_component<ecs::GlobalTransform>(child2);
    reg.get_components<ecs::GlobalTransform>()[child1]->_parent = parent;
    reg.get_components<ecs::GlobalTransform>()[child2]->_parent = parent;

    reg.emplace_component<ecs::Transform>(parent);
    reg.emplace_component<ecs::Transform>(child1);
    reg.emplace_component<ecs::Transform>(child2);
    reg.get_components<ecs::Transform>()[parent]->set_local_position({100.f, 100.f, 100.f});
    reg.get_components<ecs::Transform>()[child1]->set_local_position({60.f, 0.f, 0.f});
    reg.get_components<ecs::Transform>()[child2]->set_local_position({0.f, 30.f, 0.f});

    reg.emplace_component<components2d::Circle>(child1, 8, renderer::Color::Green);
    reg.emplace_component<components2d::Circle>(child2, 6, renderer::Color::Blue);
    reg.emplace_component<components2d::Circle>(parent, 10, renderer::Color::Red);

    reg.systems().add_system(std::make_unique<DemoMovementSystem>(parent, child1, child2));

    ecs::entity sound_entity = reg.create_entity();
    reg.emplace_component<audio::AudioSource>(sound_entity);
    reg.systems().add_system(std::make_unique<DemoSoundSystem>(sound_entity));

    ecs::entity music_entity = reg.create_entity();
    auto &music = reg.emplace_component<audio::MusicSource>(music_entity);
    music.path = "./games/grand_project-wonders-of-the-earth-550792.mp3";
    music.looping = true;
    music.play_requested = true;
}
