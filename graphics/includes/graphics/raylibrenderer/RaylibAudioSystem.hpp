#pragma once

#include "RaylibRenderer.hpp"
#include "components/AudioSource.hpp"
#include "components/MusicSource.hpp"
#include "ecs/BaseSystem.hpp"
#include <raylib.h>

namespace renderer {

class RaylibAudioSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<audio::AudioSource, audio::AudioListener, audio::MusicSource, ecs::GlobalTransform>>,
    ecs::Resources<audio::SoundQueue, CameraView>
> {
public:
    explicit RaylibAudioSystem(RaylibRenderer const& renderer);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer const& _renderer;
    audio::Mixer _mixer;
    // Last SoundQueue::master_volume given to the sound card.
    float _master_volume = 1.0f;
};

}
