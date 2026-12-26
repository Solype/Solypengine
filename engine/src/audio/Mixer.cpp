#include "audio/Mixer.hpp"
#include <algorithm>
#include <cmath>

namespace audio {

namespace {

// Below, not worth a voice.
constexpr float kSilence = 0.001f;
// Something on one side is still heard a little by the other ear.
constexpr float kWidest = 0.85f;
// Heard::cutoff, times what is left of it where a sound isn't heard any more,
// and nearly all in the way.
constexpr float kFarCutoff = 0.2f;
constexpr float kBehindCutoff = 0.02f;

}

Heard hear(Ears const& ears, glm::vec3 position, Playback const& playback)
{
    Heard heard{ std::max(playback.volume, 0.0f) * std::max(ears.volume, 0.0f), 0.0f };
    if (!playback.spatial)
        return heard;
    float const behind = std::clamp(playback.occlusion, 0.0f, 1.0f);
    heard.volume *= 1.0f - behind;
    heard.cutoff *= std::pow(kBehindCutoff, behind);
    if (!ears.placed)
        return heard;

    glm::vec3 const away = position - ears.position;
    float const distance = glm::length(away);
    float const near = std::max(playback.min_distance, 1e-3f);
    float const far = std::max(playback.max_distance, near);
    if (distance >= far) {
        heard.volume = 0.0f;
    } else if (distance > near) {
        float const t = (distance - near) / (far - near);
        heard.cutoff *= std::pow(kFarCutoff, t);
        // Natural never gets to nothing by itself: brought there smoothly.
        heard.volume *= playback.rolloff == Rolloff::Linear ? 1.0f - t : near / distance * (1.0f - t * t);
    }
    // From one side to the other while passing through: no jump.
    if (distance > 1e-6f)
        heard.pan = kWidest * glm::dot(away / distance, ears.right) * std::min(distance / near, 1.0f);
    return heard;
}

Ears Mixer::find_ears(World const& world)
{
    for (std::size_t const index : world.listeners.used_indices()) {
        if (!world.listeners.contains(index))
            continue;
        Ears ears;
        ears.volume = world.listeners[index]->volume;
        if (world.globals.contains(index)) {
            auto const& global = *world.globals[index];
            glm::vec3 const right(global.matrix[0]);
            ears.placed = true;
            ears.position = global.get_position();
            if (glm::length(right) > 1e-6f)
                ears.right = glm::normalize(right);
        }
        return ears;
    }
    Ears ears;
    if (world.camera.active) {
        ears.placed = true;
        ears.position = world.camera.eye_position();
        ears.right = renderer::swap_yz(world.camera.right);
    }
    return ears;
}

void Mixer::start(Speaker& speaker, Ears const& ears, Voice voice)
{
    voice.heard = hear(ears, voice.position, voice.playback);
    if (voice.heard.volume < kSilence)
        return;
    if (_voices.size() >= kMaxVoices) {
        auto const faintest = std::ranges::min_element(_voices, {}, [](Voice const& v) { return v.heard.volume; });
        if (faintest->heard.volume >= voice.heard.volume)
            return;
        speaker.stop(faintest->id);
        _voices.erase(faintest);
    }
    auto const id = speaker.start(voice.sound, voice.looping);
    if (!id)
        return;
    voice.id = *id;
    speaker.set(voice.id, voice.heard, std::max(voice.playback.pitch, 0.01f));
    _voices.push_back(voice);
}

void Mixer::update(Speaker& speaker, World const& world, std::vector<SoundQueue::Request> const& requests)
{
    Ears const ears = find_ears(world);
    auto const source_of = [&](Voice const& voice) -> AudioSource * {
        if (!voice.source || !world.is_valid(*voice.source) || !world.sources.contains(*voice.source))
            return nullptr;
        return &*world.sources[*voice.source];
    };
    auto const place = [&](std::size_t index, glm::vec3 otherwise) {
        return world.globals.contains(index) ? world.globals[index]->get_position() : otherwise;
    };

    // Those playing: over, moved, or changed.
    std::erase_if(_voices, [&](Voice& voice) {
        if (speaker.finished(voice.id)) {
            speaker.stop(voice.id);
            return true;
        }
        AudioSource const *source = source_of(voice);
        // A loop needs its entity; the rest ends where it was.
        bool const wanted = voice.looping
            ? source && source->looping && source->is_playing && !source->stop_requested && source->sound == voice.sound
            : !source || !source->stop_requested;
        if (wanted && source) {
            voice.position = place(static_cast<std::size_t>(*voice.source), voice.position);
            voice.playback = source->playback;
        }
        voice.heard = hear(ears, voice.position, voice.playback);
        // A loop too far stops, and starts again when it is back.
        if (!wanted || (voice.looping && voice.heard.volume < kSilence)) {
            speaker.stop(voice.id);
            return true;
        }
        speaker.set(voice.id, voice.heard, std::max(voice.playback.pitch, 0.01f));
        return false;
    });

    for (std::size_t const index : world.sources.used_indices()) {
        if (!world.sources.contains(index))
            continue;
        AudioSource& source = *world.sources[index];
        ecs::entity const entity = world.entity_at(index);
        auto const voice_of = [&](bool looping) {
            return std::ranges::any_of(_voices, [&](Voice const& v) { return v.source == entity && v.looping == looping; });
        };
        // Both in the same frame: what was playing stops, then it starts.
        bool const play = std::exchange(source.play_requested, false);
        bool const stop = std::exchange(source.stop_requested, false);
        bool const loop = source.looping && (play || (source.is_playing && !stop));
        Voice const voice{ 0, entity, source.looping, source.sound, place(index, glm::vec3(0.0f)), source.playback, {} };
        if (loop ? !voice_of(true) : play)
            start(speaker, ears, voice);
        source.is_playing = loop || voice_of(false);
    }

    for (auto const& request : requests)
        start(speaker, ears, { 0, std::nullopt, false, request.sound, request.position, request.playback, {} });
}

}
