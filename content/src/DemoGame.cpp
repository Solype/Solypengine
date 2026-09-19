#include "DemoGame.hpp"
#include "PlayerMovementSystem.hpp"
#include "Score.hpp"
#include "ScoreSystem.hpp"
#include "SpawnOnClickSystem.hpp"
#include "SpinnerSystem.hpp"
#include "audio/AudioSource.hpp"
#include "audio/MusicSource.hpp"
#include "ecs/Entity.hpp"
#include "graphics/AssetStore.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"
#include <memory>

// "Catch the dot": move the blue square onto the green circle with the
// arrow keys to score — the circle teleports away on every hit and a beep
// plays. Left-click drops a yellow marker wherever the cursor is. The red
// square just spins.
void DemoGame::on_init(ecs::registry& reg)
{
    reg.emplace_resource<game::Score>();

    // Fixed camera at the world origin, so (0,0) maps to screen center —
    // without an active camera, positions are raw screen pixels with
    // (0,0) at the top-left corner instead.
    ecs::entity camera = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(camera);
    reg.emplace_component<ecs::Transform>(camera);
    reg.emplace_component<components2d::Camera2D>(camera).active = true;

    ecs::entity player = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(player);
    reg.emplace_component<ecs::Transform>(player).set_local_position({-150.f, 80.f, 0.f});
    reg.emplace_component<components2d::Rect>(player, glm::vec2{24.f, 24.f}, renderer::Color::Blue);
    reg.emplace_component<physics::Collider2D>(player).half_extents = {12.f, 12.f};

    ecs::entity target = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(target);
    reg.emplace_component<ecs::Transform>(target).set_local_position({150.f, -80.f, 0.f});
    reg.emplace_component<components2d::Circle>(target, 14.f, renderer::Color::Green);
    reg.emplace_component<physics::Collider2D>(target).half_extents = {14.f, 14.f};

    // Spins continuously (SpinnerSystem) and carries a Collider2D, so it
    // doubles as a live example of rotation-aware collision: CollisionSystem
    // reads its GlobalTransform rotation and tests its actual (rotated)
    // bounds, not its unrotated axis-aligned box.
    ecs::entity spinner = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(spinner);
    reg.emplace_component<ecs::Transform>(spinner).set_local_position({0.f, -180.f, 0.f});
    reg.emplace_component<components2d::Rect>(spinner, glm::vec2{28.f, 28.f}, renderer::Color::Red);
    reg.emplace_component<physics::Collider2D>(spinner).half_extents = {14.f, 14.f};

    ecs::entity beep = reg.create_entity(audio::AudioSource{});

    ecs::entity score_text = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(score_text);
    reg.emplace_component<ecs::Transform>(score_text).set_local_position({-300.f, -200.f, 0.f});
    auto &text = reg.emplace_component<components2d::Text>(score_text);
    text.content = "Score: 0";
    text.size = 24.f;

    reg.systems().add_system(std::make_unique<PlayerMovementSystem>(player));
    reg.systems().add_system(std::make_unique<SpinnerSystem>(spinner));
    reg.systems().add_system(std::make_unique<ScoreSystem>(player, target, beep, score_text));
    reg.systems().add_system(std::make_unique<SpawnOnClickSystem>());

    ecs::entity music_entity = reg.create_entity();
    auto &music = reg.emplace_component<audio::MusicSource>(music_entity);
    auto store = reg.resource<assets::AssetStore>();
    if (store.is_valid()) {
        // register_asset<T>(Args&&...) is a .cpp-only template, explicitly
        // instantiated only for `const std::string&` — a raw string
        // literal deduces a different (never-instantiated) Args and fails
        // to link, so go through an actual const std::string.
        const std::string music_path = "./games/grand_project-wonders-of-the-earth-550792.mp3";
        music.music = store->register_asset<assets::MusicAsset>(music_path);
    }
    music.looping = true;
    music.play_requested = true;
}
