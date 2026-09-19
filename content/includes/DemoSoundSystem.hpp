#pragma once

#include "audio/AudioSource.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"

// Presses Space to request a sound on a dedicated entity — a minimal
// end-to-end test of AudioSource -> the backend's audio system, driven
// through the same event-based input as movement.
class DemoSoundSystem : public ecs::BaseSystem<
    ecs::Components<audio::AudioSource>,
    ecs::Resources<input::ButtonInput<input::KeyCode>>
> {
public:
    explicit DemoSoundSystem(ecs::entity sound_entity);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _sound_entity;
};
