// Headless tests of what is heard (engine/includes/audio): no sound card.

#include "audio/Mixer.hpp"
#include "ecs/Registry.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <map>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition, ...)                                   \
    do {                                                        \
        ++g_checks;                                             \
        if (!(condition)) {                                     \
            ++g_failures;                                       \
            std::printf("%s:%d: ", __func__, __LINE__);         \
            std::printf(__VA_ARGS__);                           \
            std::printf("\n");                                  \
        }                                                       \
    } while (0)

bool near(float a, float b) { return std::abs(a - b) < 1e-3f; }

// Takes notes.
struct Notes : audio::Speaker {
    struct Voice {
        std::size_t sound;
        bool looping;
        audio::Heard heard;
        float pitch = 0.0f;
        bool over = false;
    };
    std::map<int, Voice> voices;
    int started = 0;

    std::optional<int> start(renderer::AssetId sound, bool looping) override
    {
        voices[started] = { sound.value(), looping, {} };
        return started++;
    }
    void set(int voice, audio::Heard const& heard, float pitch) override
    {
        voices.at(voice).heard = heard;
        voices.at(voice).pitch = pitch;
    }
    bool finished(int voice) override { return voices.at(voice).over; }
    void stop(int voice) override { CHECK(voices.erase(voice) == 1, "stopped twice"); }
};

struct World {
    ecs::registry reg;
    sparse_array<audio::AudioSource>& sources = reg.register_component<audio::AudioSource>();
    sparse_array<audio::AudioListener>& listeners = reg.register_component<audio::AudioListener>();
    sparse_array<ecs::GlobalTransform>& globals = reg.register_component<ecs::GlobalTransform>();
    audio::Mixer mixer;
    audio::SoundQueue queue;
    Notes notes;
    renderer::CameraView camera;

    ecs::entity at(glm::vec3 position)
    {
        auto const e = reg.create_entity();
        reg.emplace_component<ecs::GlobalTransform>(e).matrix = glm::translate(glm::mat4(1.0f), position);
        return e;
    }
    void move(ecs::entity e, glm::vec3 position) { globals[e]->matrix[3] = glm::vec4(position, 1.0f); }
    void frame()
    {
        mixer.update(notes, { sources, listeners, globals, camera,
            [&](std::size_t i) { return reg.entity_from_index(i); },
            [&](ecs::entity const& e) { return reg.is_entity_valid(e); } }, queue.take());
        CHECK(mixer.voice_count() == notes.voices.size(), "voices lost");
    }
};

audio::Playback const kHere{ .spatial = true, .min_distance = 10.0f, .max_distance = 100.0f };

void test_hear()
{
    audio::Ears ears;
    ears.placed = true;
    ears.position = { 5.0f, 0.0f, 0.0f };
    auto heard = [&](glm::vec3 from, audio::Playback playback = kHere) { return audio::hear(ears, ears.position + from, playback); };

    CHECK(near(heard({ 0.0f, 0.0f, 0.0f }).volume, 1.0f) && near(heard({ 0.0f, 0.0f, 0.0f }).pan, 0.0f), "in the head");
    CHECK(near(heard({ 0.0f, 10.0f, 0.0f }).volume, 1.0f), "quieter within the near distance");
    CHECK(heard({ 0.0f, 100.0f, 0.0f }).volume == 0.0f && heard({ 0.0f, 900.0f, 0.0f }).volume == 0.0f, "heard too far");
    float last = 1.1f;
    for (float d = 10.0f; d <= 100.0f; d += 1.0f) {
        float const volume = heard({ 0.0f, d, 0.0f }).volume;
        CHECK(volume < last, "not quieter at %f", d);
        last = volume;
    }
    audio::Playback linear = kHere;
    linear.rolloff = audio::Rolloff::Linear;
    CHECK(near(heard({ 0.0f, 55.0f, 0.0f }, linear).volume, 0.5f), "linear isn't");

    CHECK(heard({ 50.0f, 0.0f, 0.0f }).pan > 0.8f && heard({ -50.0f, 0.0f, 0.0f }).pan < -0.8f, "sides");
    CHECK(near(heard({ 0.0f, 50.0f, 0.0f }).pan, 0.0f) && near(heard({ 0.0f, 0.0f, 50.0f }).pan, 0.0f), "ahead or above isn't in the middle");
    CHECK(std::abs(heard({ 0.1f, 0.0f, 0.0f }).pan) < 0.05f, "jumps from an ear to the other when passing through");

    audio::Playback behind_a_wall = kHere;
    behind_a_wall.occlusion = 0.75f;
    CHECK(near(heard({ 0.0f, 5.0f, 0.0f }, behind_a_wall).volume, 0.25f), "occlusion");
    audio::Playback everywhere = kHere;
    everywhere.spatial = false;
    CHECK(near(heard({ 900.0f, 0.0f, 0.0f }, everywhere).volume, 1.0f) && heard({ 900.0f, 0.0f, 0.0f }, everywhere).pan == 0.0f, "not everywhere");
    audio::Playback odd = kHere;
    odd.min_distance = 0.0f;
    odd.max_distance = -5.0f;
    CHECK(std::isfinite(heard({ 0.0f, 0.0f, 0.0f }, odd).volume) && heard({ 1.0f, 0.0f, 0.0f }, odd).volume == 0.0f, "odd distances");
}

void test_ears()
{
    World w;
    w.queue.play(renderer::AssetId(1), { 5000.0f, 0.0f, 0.0f }, kHere);
    w.frame();
    CHECK(w.notes.voices.size() == 1 && near(w.notes.voices[0].heard.volume, 1.0f), "nobody to hear: not heard as it is");

    // The screen's camera: looks along +y, its right is the renderers'.
    w.camera.active = true;
    w.camera.right = { 1.0f, 0.0f, 0.0f };
    w.queue.play(renderer::AssetId(2), { 50.0f, 0.0f, 0.0f }, kHere);
    w.frame();
    CHECK(w.notes.voices.size() == 2 && w.notes.voices[1].heard.pan > 0.8f, "not from the camera");

    // A listener has priority, turned half way: the other ear.
    auto const ears = w.at({ 0.0f, 0.0f, 0.0f });
    w.reg.emplace_component<audio::AudioListener>(ears).volume = 0.5f;
    w.globals[ears]->matrix = glm::rotate(glm::mat4(1.0f), glm::radians(180.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    w.frame();
    CHECK(w.notes.voices[1].heard.pan < -0.8f && w.notes.voices[1].heard.volume < 0.2f, "not from the listener");
    w.queue.play(renderer::AssetId(3));
    w.frame();
    CHECK(near(w.notes.voices[2].heard.volume, 0.5f) && w.notes.voices[2].heard.pan == 0.0f, "the listener's volume");
}

void test_source()
{
    World w;
    w.reg.emplace_component<audio::AudioListener>(w.at({ 0.0f, 0.0f, 0.0f }));
    auto const gun = w.at({ 20.0f, 0.0f, 0.0f });
    w.reg.emplace_component<audio::AudioSource>(gun) = { .sound = renderer::AssetId(7), .play_requested = true, .playback = kHere };
    auto source = [&]() -> audio::AudioSource& { return *w.sources[gun]; };
    w.frame();
    CHECK(w.notes.started == 1 && w.notes.voices[0].sound == 7 && !source().play_requested && source().is_playing, "not played");
    w.frame();
    CHECK(w.notes.started == 1, "played again by itself");
    float const close = w.notes.voices[0].heard.volume;
    w.move(gun, { -60.0f, 0.0f, 0.0f });
    source().playback.pitch = 2.0f;
    source().play_requested = true;
    w.frame();
    CHECK(w.notes.voices.size() == 2, "the second one didn't start over the first");
    CHECK(w.notes.voices[0].heard.volume < close && w.notes.voices[0].heard.pan < 0.0f && w.notes.voices[0].pitch == 2.0f, "doesn't follow");
    w.notes.voices[0].over = true;
    w.frame();
    CHECK(w.notes.voices.size() == 1 && source().is_playing, "over, but kept");
    source().stop_requested = true;
    w.frame();
    CHECK(w.notes.voices.empty() && !source().is_playing && !source().stop_requested, "not stopped");

    // Its entity gone, and its index somebody else's: it ends where it was.
    source().play_requested = true;
    w.frame();
    float const there = w.notes.voices.begin()->second.heard.volume;
    w.reg.delete_entity(gun);
    auto const other = w.at({ 0.0f, 0.0f, 0.0f });
    w.reg.emplace_component<audio::AudioSource>(other);
    w.frame();
    CHECK(w.notes.voices.size() == 1 && near(w.notes.voices.begin()->second.heard.volume, there), "cut, or moved to another");
    CHECK(!w.sources[other]->is_playing, "another's sound");
}

void test_loop()
{
    World w;
    w.reg.emplace_component<audio::AudioListener>(w.at({ 0.0f, 0.0f, 0.0f }));
    auto const engine = w.at({ 20.0f, 0.0f, 0.0f });
    w.reg.emplace_component<audio::AudioSource>(engine) = { .sound = renderer::AssetId(3), .looping = true, .playback = kHere };
    auto source = [&]() -> audio::AudioSource& { return *w.sources[engine]; };
    w.frame();
    CHECK(w.notes.voices.empty(), "started by itself");
    source().play_requested = true;
    w.frame();
    source().play_requested = true;
    w.frame();
    CHECK(w.notes.started == 1 && w.notes.voices[0].looping, "not one loop");
    w.move(engine, { 500.0f, 0.0f, 0.0f });
    w.frame();
    CHECK(w.notes.voices.empty() && source().is_playing, "a voice for what isn't heard");
    w.move(engine, { 20.0f, 0.0f, 0.0f });
    w.frame();
    CHECK(w.notes.voices.size() == 1, "doesn't come back");
    source().sound = renderer::AssetId(4);
    w.frame();
    CHECK(w.notes.voices.size() == 1 && w.notes.voices.begin()->second.sound == 4, "not the new sound");
    source().stop_requested = true;
    w.frame();
    w.frame();
    CHECK(w.notes.voices.empty() && !source().is_playing, "not stopped");
    source().play_requested = true;
    w.frame();
    source().looping = false;
    w.frame();
    CHECK(w.notes.voices.empty() && !source().is_playing, "loops though it doesn't anymore");
    source().looping = source().play_requested = true;
    w.frame();
    w.reg.delete_entity(engine);
    w.frame();
    CHECK(w.notes.voices.empty(), "a loop without its entity");
}

void test_too_many()
{
    World w;
    w.reg.emplace_component<audio::AudioListener>(w.at({ 0.0f, 0.0f, 0.0f }));
    w.queue.play(renderer::AssetId(1), { 0.0f, 500.0f, 0.0f }, kHere);
    w.frame();
    CHECK(w.notes.started == 0, "started out of reach");
    // In the same tick, all of them.
    for (std::size_t i = 0; i < audio::Mixer::kMaxVoices; ++i)
        w.queue.play(renderer::AssetId(1), { 0.0f, i == 5 ? 60.0f : 30.0f, 0.0f }, kHere);
    w.frame();
    CHECK(w.notes.voices.size() == audio::Mixer::kMaxVoices, "%zu voices", w.notes.voices.size());
    w.queue.play(renderer::AssetId(2), { 0.0f, 90.0f, 0.0f }, kHere);
    w.frame();
    CHECK(w.notes.voices.count(5) == 1, "a fainter one took a voice");
    w.queue.play(renderer::AssetId(2), { 0.0f, 10.0f, 0.0f }, kHere);
    w.frame();
    CHECK(w.notes.voices.size() == audio::Mixer::kMaxVoices && w.notes.voices.count(5) == 0, "the faintest didn't give way");
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s\nChecks what is heard, without a sound card.\nExample: ctest --test-dir build-tests -R audio\n", argv[0]);
        return 0;
    }
    test_hear();
    test_ears();
    test_source();
    test_loop();
    test_too_many();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
