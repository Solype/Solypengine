#pragma once

#include "audio/SoundQueue.hpp"
#include "components/AudioSource.hpp"
#include "components/GlobalTransform.hpp"
#include "ecs/SparseArray.hpp"
#include "graphics/CameraView.hpp"
#include <functional>
#include <optional>
#include <vector>

namespace audio {

// Who hears, and from where.
struct Ears {
    // Nowhere: every sound is heard as if it weren't spatial.
    bool placed = false;
    glm::vec3 position{ 0.0f };
    glm::vec3 right{ 1.0f, 0.0f, 0.0f };
    float volume = 1.0f;
};

// What reaches them of a sound.
struct Heard {
    float volume = 0.0f;
    float pan = 0.0f; // -1: all on the left, 1: all on the right
    // Nothing over that, Hz: far away or behind something, a sound is duller.
    float cutoff = kClear;
    static constexpr float kClear = 20000.0f;
};
Heard hear(Ears const& ears, glm::vec3 position, Playback const& playback);

// What actually plays, given by the renderer.
class Speaker {
public:
    virtual ~Speaker() = default;
    // Starts `sound` and says what to call it from then on, or nothing if it
    // can't. Its set() follows.
    virtual std::optional<int> start(renderer::AssetId sound, bool looping) = 0;
    virtual void set(int voice, Heard const& heard, float pitch) = 0;
    // Over: a looping one never is.
    virtual bool finished(int voice) = 0;
    virtual void stop(int voice) = 0;
};

// Turns the components and the queue into voices of a Speaker, at every
// frame. The renderer's audio system has one.
class Mixer {
public:
    // At once; past that, the faintest gives way.
    static constexpr std::size_t kMaxVoices = 96;

    struct World {
        sparse_array<AudioSource>& sources;
        sparse_array<AudioListener>& listeners;
        sparse_array<ecs::GlobalTransform>& globals;
        // The screen's, if any.
        renderer::CameraView camera;
        std::function<ecs::entity(std::size_t)> entity_at;
        std::function<bool(ecs::entity const&)> is_valid;
    };
    void update(Speaker& speaker, World const& world, std::vector<SoundQueue::Request> const& requests);

    std::size_t voice_count() const { return _voices.size(); }

private:
    struct Voice {
        int id = 0;
        std::optional<ecs::entity> source;
        bool looping = false;
        renderer::AssetId sound{0};
        glm::vec3 position{ 0.0f };
        Playback playback;
        Heard heard;
    };

    static Ears find_ears(World const& world);
    void start(Speaker& speaker, Ears const& ears, Voice voice);

    std::vector<Voice> _voices;
};

}
