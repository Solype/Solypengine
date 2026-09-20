#pragma once

#include "RaylibRenderer.hpp"
#include "components/AudioSource.hpp"
#include "components/MusicSource.hpp"
#include "ecs/BaseSystem.hpp"
#include <raylib.h>

namespace renderer {

class RaylibAudioSystem : public ecs::BaseSystem<
    ecs::Components<audio::AudioSource, audio::MusicSource>
> {
public:
    explicit RaylibAudioSystem(RaylibRenderer const& renderer);
    ~RaylibAudioSystem() override;

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer const& _renderer;

    // Built-in test beep, used when an AudioSource has no valid/registered
    // sound — generated lazily so it never loads before the audio device
    // is actually initialized.
    bool _beep_loaded = false;
    Sound _beep{};
};

}
