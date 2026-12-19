#include "graphics/raylibrenderer/RaylibSpeaker.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace renderer {

namespace {

// Of a stream's two halves: 0.19 s at 44100 Hz, longer than any frame.
constexpr unsigned int kLoopFrames = 8192;

// A short synthesized beep: something to hear without any file.
Wave generate_beep_wave()
{
    constexpr unsigned int sample_rate = 44100;
    constexpr float duration = 0.15f;
    constexpr float frequency = 440.0f;

    Wave wave{};
    wave.frameCount = static_cast<unsigned int>(sample_rate * duration);
    wave.sampleRate = sample_rate;
    wave.sampleSize = 16;
    wave.channels = 1;
    auto *samples = static_cast<short*>(MemAlloc(wave.frameCount * static_cast<unsigned int>(sizeof(short))));
    for (unsigned int i = 0; i < wave.frameCount; ++i) {
        float const t = static_cast<float>(i) / static_cast<float>(sample_rate);
        samples[i] = static_cast<short>(32000.0f * std::sin(2.0f * std::numbers::pi_v<float> * frequency * t));
    }
    wave.data = samples;
    return wave;
}

}

void RaylibSpeaker::add(AssetId id, std::string const& path)
{
    Loaded loaded;
    loaded.path = path;
    loaded.sound = LoadSound(path.c_str());
    if (IsSoundValid(loaded.sound))
        _sounds.emplace(id, loaded);
}

void RaylibSpeaker::clear()
{
    while (!_voices.empty())
        stop(_voices.begin()->first);
    for (auto& [id, loaded] : _sounds) {
        UnloadSound(loaded.sound);
        if (loaded.wave_read)
            UnloadWave(loaded.wave);
    }
    _sounds.clear();
}

RaylibSpeaker::Loaded& RaylibSpeaker::beep()
{
    // 0: no asset has it.
    auto const [found, added] = _sounds.try_emplace(AssetId(0));
    Loaded& loaded = found->second;
    if (added) {
        loaded.wave = generate_beep_wave();
        loaded.sound = LoadSoundFromWave(loaded.wave);
        WaveFormat(&loaded.wave, static_cast<int>(loaded.wave.sampleRate), 32, 1);
        loaded.wave_read = true;
    }
    return loaded;
}

std::optional<int> RaylibSpeaker::start(AssetId sound, bool looping)
{
    if (!IsAudioDeviceReady())
        return std::nullopt;
    auto const found = _sounds.find(sound);
    Loaded& loaded = found != _sounds.end() ? found->second : beep();

    Voice voice;
    if (looping) {
        if (!loaded.wave_read) {
            loaded.wave_read = true;
            loaded.wave = LoadWave(loaded.path.c_str());
            if (IsWaveValid(loaded.wave))
                WaveFormat(&loaded.wave, static_cast<int>(loaded.wave.sampleRate), 32, static_cast<int>(loaded.wave.channels));
        }
        if (!IsWaveValid(loaded.wave))
            return std::nullopt;
        SetAudioStreamBufferSizeDefault(static_cast<int>(kLoopFrames));
        voice.stream = LoadAudioStream(loaded.wave.sampleRate, 32, loaded.wave.channels);
        SetAudioStreamBufferSizeDefault(0);
        if (!IsAudioStreamValid(voice.stream))
            return std::nullopt;
        // Unordered maps don't move what they hold.
        voice.loop = &loaded.wave;
        feed(voice);
        PlayAudioStream(voice.stream);
    } else {
        voice.alias = LoadSoundAlias(loaded.sound);
        if (!IsSoundValid(voice.alias))
            return std::nullopt;
        PlaySound(voice.alias);
    }
    int const id = _next_voice++;
    _voices.emplace(id, voice);
    return id;
}

void RaylibSpeaker::feed(Voice& voice)
{
    unsigned int const channels = voice.loop->channels;
    auto const *samples = static_cast<float const *>(voice.loop->data);
    while (IsAudioStreamProcessed(voice.stream)) {
        _frames.resize(static_cast<std::size_t>(kLoopFrames) * channels);
        for (unsigned int done = 0; done < kLoopFrames;) {
            unsigned int const count = std::min(kLoopFrames - done, voice.loop->frameCount - voice.at);
            std::copy_n(samples + static_cast<std::size_t>(voice.at) * channels, static_cast<std::size_t>(count) * channels,
                _frames.begin() + static_cast<std::ptrdiff_t>(done) * channels);
            done += count;
            voice.at = (voice.at + count) % voice.loop->frameCount;
        }
        UpdateAudioStream(voice.stream, _frames.data(), static_cast<int>(kLoopFrames));
    }
}

void RaylibSpeaker::set(int id, audio::Heard const& heard, float pitch)
{
    Voice const& voice = _voices.at(id);
    // raylib's pan goes from 1, the left (whatever it says), to 0.
    float const pan = 0.5f - 0.5f * std::clamp(heard.pan, -1.0f, 1.0f);
    if (voice.loop) {
        SetAudioStreamVolume(voice.stream, heard.volume);
        SetAudioStreamPitch(voice.stream, pitch);
        SetAudioStreamPan(voice.stream, pan);
    } else {
        SetSoundVolume(voice.alias, heard.volume);
        SetSoundPitch(voice.alias, pitch);
        SetSoundPan(voice.alias, pan);
    }
}

bool RaylibSpeaker::finished(int id)
{
    Voice& voice = _voices.at(id);
    if (!voice.loop)
        return !IsSoundPlaying(voice.alias);
    feed(voice);
    return false;
}

void RaylibSpeaker::stop(int id)
{
    auto const found = _voices.find(id);
    if (found == _voices.end())
        return;
    if (found->second.loop) {
        StopAudioStream(found->second.stream);
        UnloadAudioStream(found->second.stream);
    } else {
        StopSound(found->second.alias);
        UnloadSoundAlias(found->second.alias);
    }
    _voices.erase(found);
}

}
