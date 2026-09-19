#include "DemoSoundSystem.hpp"
#include "ecs/Command.hpp"

DemoSoundSystem::DemoSoundSystem(ecs::entity sound_entity)
    : _sound_entity(sound_entity)
{
}

void DemoSoundSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto input = sys_con.resource<::input::ButtonInput<::input::KeyCode>>();
    if (!input.is_valid())
        return;

    if (input.get()->just_pressed(::input::KeyCode::Space)) {
        auto &source = sys_con.get<audio::AudioSource>(_sound_entity);
        source->play_requested = true;
    }
}
