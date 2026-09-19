#include "graphics/raylibrenderer/RaylibAudioSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace renderer {

namespace {

// A short synthesized beep, used as the built-in test sound for an
// AudioSource with an empty path — no asset file needed to exercise the
// AudioSource -> RaylibAudioSystem path.
Wave generate_beep_wave()
{
    constexpr unsigned int sample_rate = 44100;
    constexpr float duration = 0.15f;
    constexpr float frequency = 440.0f;
    unsigned int frame_count = static_cast<unsigned int>(sample_rate * duration);

    Wave wave{};
    wave.frameCount = frame_count;
    wave.sampleRate = sample_rate;
    wave.sampleSize = 16;
    wave.channels = 1;

    auto *samples = static_cast<short*>(malloc(frame_count * sizeof(short)));
    for (unsigned int i = 0; i < frame_count; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sample_rate);
        samples[i] = static_cast<short>(32000.0f * std::sin(2.0f * std::numbers::pi_v<float> * frequency * t));
    }
    wave.data = samples;
    return wave;
}

}

RaylibAudioSystem::~RaylibAudioSystem()
{
    if (_beep_loaded)
        UnloadSound(_beep);
    for (auto& [path, sound] : _sounds)
        UnloadSound(sound);
    for (auto& [path, music] : _musics)
        UnloadMusicStream(music);
}

Sound RaylibAudioSystem::get_or_load_sound(std::string const& path)
{
    if (path.empty()) {
        if (!_beep_loaded) {
            Wave wave = generate_beep_wave();
            _beep = LoadSoundFromWave(wave);
            UnloadWave(wave);
            _beep_loaded = true;
        }
        return _beep;
    }

    auto it = _sounds.find(path);
    if (it != _sounds.end())
        return it->second;

    Sound sound = LoadSound(path.c_str());
    return _sounds.emplace(path, sound).first->second;
}

Music& RaylibAudioSystem::get_or_load_music(std::string const& path)
{
    auto it = _musics.find(path);
    if (it != _musics.end())
        return it->second;

    Music music = LoadMusicStream(path.c_str());
    return _musics.emplace(path, music).first->second;
}

void RaylibAudioSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, source] : sys_con.query<audio::AudioSource>())
    {
        if (source.play_requested) {
            PlaySound(get_or_load_sound(source.path));
            source.play_requested = false;
        }
    }

    for (auto [entity, music] : sys_con.query<audio::MusicSource>())
    {
        if (music.path.empty())
            continue;

        Music& stream = get_or_load_music(music.path);

        if (music.play_requested) {
            stream.looping = music.looping;
            PlayMusicStream(stream);
            music.is_playing = true;
            music.play_requested = false;
        }

        if (music.stop_requested) {
            StopMusicStream(stream);
            music.is_playing = false;
            music.stop_requested = false;
        }

        if (music.is_playing)
            UpdateMusicStream(stream);
    }
}

}
