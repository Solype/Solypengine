#include "graphics/raylibrenderer/RaylibAudioSystem.hpp"
#include "ecs/Command.hpp"
#include <algorithm>

namespace renderer {

RaylibAudioSystem::RaylibAudioSystem(RaylibRenderer const& renderer)
    : _renderer(renderer)
{
}

void RaylibAudioSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    std::vector<audio::SoundQueue::Request> requests;
    if (auto queue = sys_con.resource<audio::SoundQueue>(); queue.is_valid()) {
        requests = queue->take();
        if (float const volume = std::clamp(queue->master_volume, 0.0f, 1.0f); volume != _master_volume) {
            _master_volume = volume;
            SetMasterVolume(volume);
        }
    }
    CameraView camera;
    if (auto view = sys_con.resource<CameraView>(); view.is_valid())
        camera = *view.operator->().operator->();
    _mixer.update(_renderer.speaker(), {
        sys_con.components<audio::AudioSource>(),
        sys_con.components<audio::AudioListener>(),
        sys_con.components<ecs::GlobalTransform>(),
        camera,
        [&](std::size_t index) { return sys_con.entity_from_index(index); },
        [&](ecs::entity const& e) { return sys_con.is_entity_valid(e); },
    }, requests);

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
