#pragma once

#include "components/AudioSource.hpp"
#include <glm/glm.hpp>
#include <utility>
#include <vector>

namespace audio {

// Resource: sounds played once, from no entity. As many as needed in a tick,
// from any system:
//   queue->play(shot, transform.get_position(), { .volume = 0.8f });
// On a dedicated server, they go nowhere.
class SoundQueue {
public:
    struct Request {
        renderer::AssetId sound{0};
        glm::vec3 position{ 0.0f };
        Playback playback;
    };

    // At `position`.
    void play(renderer::AssetId sound, glm::vec3 position, Playback playback = {})
    {
        playback.spatial = true;
        _requests.push_back({ sound, position, playback });
    }
    // The same everywhere.
    void play(renderer::AssetId sound, Playback playback = {})
    {
        playback.spatial = false;
        _requests.push_back({ sound, glm::vec3(0.0f), playback });
    }

    // Of all that is heard, music included: the player's setting, 0 to 1.
    float master_volume = 1.0f;

    // The renderer's audio system, at every frame.
    std::vector<Request> take() { return std::exchange(_requests, {}); }

private:
    std::vector<Request> _requests;
};

}
