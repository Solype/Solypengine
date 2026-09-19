#pragma once

#include "audio/AudioSource.hpp"
#include "audio/MusicSource.hpp"
#include "ecs/BaseSystem.hpp"
#include <raylib.h>
#include <string>
#include <unordered_map>

namespace renderer {

class RaylibAudioSystem : public ecs::BaseSystem<
    ecs::Components<audio::AudioSource, audio::MusicSource>
> {
public:
    ~RaylibAudioSystem() override;

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    Sound get_or_load_sound(std::string const& path);
    Music& get_or_load_music(std::string const& path);

    std::unordered_map<std::string, Sound> _sounds;
    std::unordered_map<std::string, Music> _musics;

    bool _beep_loaded = false;
    Sound _beep{};
};

}
