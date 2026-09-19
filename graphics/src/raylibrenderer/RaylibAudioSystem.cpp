#include "graphics/raylibrenderer/RaylibAudioSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace renderer {

namespace {

// A short synthesized beep, used as the built-in test sound for an
// AudioSource with no valid/registered sound — no asset file needed to
// exercise the AudioSource -> RaylibAudioSystem path.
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

RaylibAudioSystem::RaylibAudioSystem(RaylibRenderer const& renderer)
    : _renderer(renderer)
{
}

RaylibAudioSystem::~RaylibAudioSystem()
{
    if (_beep_loaded)
        UnloadSound(_beep);
}

void RaylibAudioSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, source] : sys_con.query<audio::AudioSource>())
    {
        if (!source.play_requested)
            continue;

        source.play_requested = false;

        if (const Sound* sound = _renderer.get_sound(source.sound)) {
            PlaySound(*sound);
            continue;
        }

        if (!_beep_loaded) {
            Wave wave = generate_beep_wave();
            _beep = LoadSoundFromWave(wave);
            UnloadWave(wave);
            _beep_loaded = true;
        }
        PlaySound(_beep);
    }

    for (auto [entity, music] : sys_con.query<audio::MusicSource>())
    {
        const Music* stream = _renderer.get_music(music.music);
        if (!stream)
            continue;

        // PlayMusicStream/UpdateMusicStream/StopMusicStream take Music by
        // value, but it's a handle-like struct sharing the underlying
        // decoder state, so calling them on a fresh copy each time (with
        // the current looping flag applied) is fine — it isn't a deep
        // copy of audio data, and there's no other way to flip `looping`
        // through a const getter.
        Music playable = *stream;
        playable.looping = music.looping;

        if (music.play_requested) {
            PlayMusicStream(playable);
            music.is_playing = true;
            music.play_requested = false;
        }

        if (music.stop_requested) {
            StopMusicStream(playable);
            music.is_playing = false;
            music.stop_requested = false;
        }

        if (music.is_playing)
            UpdateMusicStream(playable);
    }
}

}
