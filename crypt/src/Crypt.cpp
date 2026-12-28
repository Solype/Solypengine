#include "Rules.hpp"
#include "animation/Pose.hpp"
#include "audio/SoundQueue.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ecs/Declare.hpp"
#include "ecs/EngineState.hpp"
#include "game/GameInterface.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Environment.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

// The pictures and the sounds of crypt (Rules.hpp). CRYPT_DEMO: it plays by itself,
// then closes. CRYPT_TALL: a picture as high as a phone's.
namespace {

using renderer::Color;
using components3d::CuboidChunk;
using components3d::Light;
using components3d::Surface;
constexpr float kMeter = 78.0f, kHigh = 0.6f; // the walls, for one to see over them
constexpr float kPi = glm::pi<float>();
constexpr glm::vec3 kUp{ 0.0f, 0.0f, 1.0f };
// The clips of the two models, in their order.
enum Clip { Idle = 0, Walk = 1, Run = 2, Throw = 4, Cheer = 5, Calm = 7 };

glm::vec3 place(glm::vec2 at, float high = 0.0f) { return glm::vec3(at, high) * kMeter; }
glm::quat facing(glm::vec2 way) { return glm::angleAxis(std::atan2(way.y, way.x) + kPi / 2.0f, kUp); }
float dice(int i, int j = 0)
{
    float const x = std::sin(static_cast<float>(i) * 127.1f + static_cast<float>(j) * 311.7f) * 43758.547f;
    return x - std::floor(x);
}

struct Bit {
    glm::vec3 at, speed;
    float size, left;
    Color color;
};

struct Crypt {
    crypt::World world;
    crypt::Pilot pilot;
    bool demo = false, tall = false;
    float over = 0.0f, shake = 0.0f, stepped = 0.0f, red = 0.0f;
    glm::vec2 look{ 0.0f };
    std::vector<Bit> bits;
    ecs::entity knight{ 0, 0 }, hand{ 0, 0 }, torch{ 0, 0 }, light{ 0, 0 }, glow{ 0, 0 }, camera{ 0, 0 }, lid{ 0, 0 }, coins{ 0, 0 };
    std::vector<ecs::entity> skeletons, walls, rubble, lamps;
    ecs::entity plate{ 0, 0 }, goal{ 0, 0 }, keys{ 0, 0 }, health{ 0, 0 }, title{ 0, 0 }, below{ 0, 0 };
    std::map<std::string, renderer::AssetId> sounds;
};

void burst(std::vector<Bit>& bits, glm::vec3 at, int many, float strength, Color color, Color other)
{
    for (int i = 0; i < many; ++i) {
        int const seed = static_cast<int>(bits.size()) * 7 + i;
        float const turn = dice(seed) * 2.0f * kPi;
        bits.push_back({ at + glm::vec3(dice(seed, 1) - 0.5f, dice(seed, 2) - 0.5f, dice(seed, 3)) * kMeter,
            glm::vec3(std::cos(turn), std::sin(turn), 0.8f + dice(seed, 4)) * strength * (0.4f + dice(seed, 5)), 6.0f + 12.0f * dice(seed, 6), 0.8f + dice(seed, 7), i % 3 ? color : other });
    }
}

}

SYSTEM(CryptSystem,
    ecs::Components<ecs::Transform, ecs::GlobalTransform, components3d::SkeletalAnimation, components3d::BoneRotations, components3d::Camera, Light, CuboidChunk, components2d::Text, components2d::Visibility>,
    ecs::Resources<ecs::EngineState, Crypt, audio::SoundQueue, renderer::WindowInfo, renderer::Environment, input::ButtonInput<input::KeyCode>, input::ButtonInput<input::MouseButton>>)
{
    void execute(float dt, Accessor sys, ecs::Command&) override
    {
        auto held = sys.resource<Crypt>();
        Crypt& game = *held.operator->().operator->();
        crypt::World& world = game.world;

        // ---- what is asked
        crypt::Input input;
        bool again = false;
        {
            using input::KeyCode;
            auto keys = sys.resource<input::ButtonInput<KeyCode>>();
            auto const down = [&](KeyCode a, KeyCode b) { return keys->pressed(a) || keys->pressed(b) ? 1.0f : 0.0f; };
            input.move = { down(KeyCode::D, KeyCode::Right) - down(KeyCode::A, KeyCode::Left), down(KeyCode::S, KeyCode::Down) - down(KeyCode::W, KeyCode::Up) };
            input.sprint = keys->pressed(KeyCode::LeftShift);
            input.torch = keys->just_pressed(KeyCode::H) || keys->just_pressed(KeyCode::F);
            input.strike = keys->just_pressed(KeyCode::Space) || keys->just_pressed(KeyCode::E)
                || sys.resource<input::ButtonInput<input::MouseButton>>()->just_pressed(input::MouseButton::Left);
            again = keys->just_pressed(KeyCode::Enter) || keys->just_pressed(KeyCode::R);
            if (keys->just_pressed(KeyCode::Escape))
                sys.resource<ecs::EngineState>()->should_stop = true;
        }
        if (game.demo)
            input = sys.resource<ecs::EngineState>()->tick < 90 ? crypt::Input{} : game.pilot.play(world, dt);
        if (world.phase != crypt::Phase::Playing) {
            game.over += dt;
            if (game.demo && game.over > 3.0f)
                sys.resource<ecs::EngineState>()->should_stop = true;
            if (again && game.over > 0.5f) {
                world.reset();
                game.over = 0.0f;
                game.bits.clear();
                game.look = world.knight.at;
            }
        }
        world.step(input, dt);

        // ---- what happened
        auto sounds = sys.resource<audio::SoundQueue>();
        auto const play = [&](std::string const& name, glm::vec2 at, float volume) {
            sounds->play(game.sounds.at(name), place(at, 1.0f), { .volume = volume, .min_distance = 900.0f, .max_distance = 3000.0f });
        };
        for (crypt::Event const& event : world.events) {
            using crypt::What;
            int const any = static_cast<int>(world.time * 60.0f);
            switch (event.what) {
            case What::Strike: play("whoosh", event.at, 0.7f); break;
            case What::Hit:
                play("crate0", event.at, 0.9f);
                game.shake = 0.5f;
                burst(game.bits, place(event.at, 1.2f), 8, 160.0f, Color(0.9f, 0.88f, 0.78f), Color(1.0f, 0.8f, 0.3f));
                break;
            case What::Fall:
                play("bones" + std::to_string(any % 3), event.at, 1.0f);
                game.shake = 0.6f;
                burst(game.bits, place(event.at, 1.0f), 18, 220.0f, Color(0.9f, 0.88f, 0.78f), Color(0.6f, 0.58f, 0.5f));
                break;
            case What::Break:
                play("wall_down", event.at, 1.0f);
                play("blast0", event.at, 0.6f);
                game.shake = 1.0f;
                burst(game.bits, place(event.at, 0.8f), 60, 330.0f, Color(0.5f, 0.5f, 0.56f), Color(0.34f, 0.34f, 0.42f));
                break;
            case What::Seen: play("error", event.at, 0.9f); break;
            case What::Hurt:
                play("crate1", event.at, 1.0f);
                game.shake = 1.0f;
                game.red = 1.0f;
                break;
            case What::Gold:
                play("shine", event.at, 1.0f);
                burst(game.bits, place(event.at, 1.0f), 30, 260.0f, Color(1.0f, 0.8f, 0.25f), Color(1.0f, 0.95f, 0.6f));
                break;
            case What::Won: play("start", event.at, 1.0f); break;
            case What::Lost: play("bones0", event.at, 1.0f); break;
            case What::Torch: play("click", event.at, 0.8f); break;
            case What::Step: break;
            }
        }
        crypt::Knight const& knight = world.knight;
        game.stepped += knight.speed * dt;
        if (game.stepped > 1.25f) {
            game.stepped = 0.0f;
            play("step" + std::to_string(static_cast<int>(world.time * 10.0f) % 5), knight.at, knight.speed > 3.0f ? 0.8f : 0.3f);
        }

        // ---- the knight and its torch
        float const t = static_cast<float>(sys.resource<ecs::EngineState>()->tick) / 60.0f;
        auto const put = [&](ecs::entity what, glm::vec3 where, glm::quat turned) {
            auto& transform = sys.get<ecs::Transform>(what);
            transform->set_local_position(where);
            transform->set_local_rotation(turned);
        };
        auto const show = [&](ecs::entity what, bool shown) { sys.get<components2d::Visibility>(what)->visible = shown; };
        auto const act = [&](ecs::entity who, int clip, float speed, bool looping = true) {
            auto& one = sys.get<components3d::SkeletalAnimation>(who);
            if (one->clip != clip)
                one->time = 0.0f;
            one->clip = clip;
            one->speed = speed;
            one->looping = looping;
        };
        bool const striking = knight.strike < 0.45f;
        put(game.knight, place(knight.at), facing(knight.way));
        if (world.phase == crypt::Phase::Won)
            act(game.knight, Cheer, 1.2f);
        else if (striking)
            act(game.knight, Throw, 2.8f, false);
        else if (knight.speed > 3.0f)
            act(game.knight, Run, 1.0f);
        else
            act(game.knight, knight.speed > 0.0f ? Walk : Idle, knight.speed > 0.0f ? 1.5f : 1.0f);
        glm::vec3 const across{ 1.0f, 0.0f, 0.0f };
        auto& turns = sys.get<components3d::BoneRotations>(game.knight)->turns;
        turns.clear();
        if (!striking && world.phase == crypt::Phase::Playing)
            turns = { { "upperarm.r", glm::angleAxis(-1.15f, across) }, { "lowerarm.r", glm::angleAxis(-0.35f, across) } };
        glm::vec3 const hand = sys.get<ecs::GlobalTransform>(game.hand)->get_position() + kUp * 14.0f;
        put(game.torch, hand, facing(knight.way));
        put(game.light, hand + kUp * 62.0f + glm::vec3(knight.way, 0.0f) * 22.0f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        auto const flicker = [&](int i) { return 1.0f + 0.09f * std::sin(t * 9.0f + static_cast<float>(i) * 2.0f) + 0.06f * std::sin(t * 21.0f + static_cast<float>(i)); };
        sys.get<Light>(game.light)->intensity = knight.torch ? 3.0f * flicker(0) : 0.0f;
        for (std::size_t i = 0; i < game.lamps.size(); ++i)
            sys.get<Light>(game.lamps[i])->intensity = 3.4f * flicker(static_cast<int>(i) + 1);

        // ---- the walls, the gold
        for (std::size_t i = 0; i < world.walls.size(); ++i) {
            show(game.walls[i], !world.walls[i].broken);
            if (game.rubble[i] != game.camera)
                show(game.rubble[i], world.walls[i].broken);
        }
        put(game.lid, place(world.gold + glm::vec2(0.0f, -0.56f), 0.5f), glm::angleAxis(knight.gold ? 1.7f : 0.0f, across));
        show(game.coins, !knight.gold);

        // ---- the skeletons, what shines
        CuboidChunk shining;
        auto const shine = [&](glm::vec3 at, glm::vec3 size, Color color, glm::quat turned = { 1.0f, 0.0f, 0.0f, 0.0f }) {
            shining.add({ .position = at, .size = size, .color = color, .specular = 0.0f, .surface = Surface::Glow, .rotation = turned });
        };
        for (std::size_t i = 0; i < world.skeletons.size(); ++i) {
            crypt::Skeleton const& one = world.skeletons[i];
            glm::quat turned = facing(one.way);
            using crypt::Mind;
            if (one.mind == Mind::Down) {
                float const k = std::min(one.since / 0.45f, 1.0f);
                turned = turned * glm::angleAxis(k * k * 1.5f, across);
                act(game.skeletons[i], Calm, 0.0f);
            } else if (one.mind == Mind::Stunned) {
                turned = turned * glm::angleAxis(0.25f * std::sin(one.since * 18.0f) * std::exp(-one.since * 2.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                act(game.skeletons[i], Idle, 0.4f);
            } else {
                act(game.skeletons[i], one.speed > 3.0f ? Run : one.speed > 0.0f ? Walk : Calm, one.speed > 3.0f ? 1.0f : one.speed > 0.0f ? one.speed * 0.75f : 1.0f);
            }
            put(game.skeletons[i], place(one.at, one.mind == Mind::Down ? 0.25f : 0.0f), turned);
            if (one.mind == Mind::Down)
                continue;
            glm::vec2 const side{ one.way.y, -one.way.x };
            Color const eyes = one.mind == Mind::Chase ? Color(1.0f, 0.25f, 0.2f) : Color(0.5f, 0.9f, 1.0f);
            for (float const k : { -1.0f, 1.0f })
                shine(place(one.at) + glm::vec3(one.way * 41.0f + side * (k * 13.0f), 112.0f), { 9.0f, 10.0f, 5.0f }, eyes, facing(one.way));
            // What it thinks, over its head: an exclamation mark, or how much it has made out.
            glm::vec3 const over = place(one.at, 3.0f);
            if (one.mind == Mind::Chase) {
                shine(over + kUp * 16.0f, { 14.0f, 40.0f, 14.0f }, Color(1.0f, 0.3f, 0.25f));
                shine(over, { 14.0f, 11.0f, 14.0f }, Color(1.0f, 0.3f, 0.25f));
            } else if (one.notice > 0.05f || one.mind == Mind::Look) {
                float const full = std::max(one.notice, 0.12f);
                shine(over, glm::vec3(20.0f + 24.0f * full), Color(1.0f, 0.8f, 0.3f), glm::angleAxis(t * 3.0f, kUp) * glm::angleAxis(0.8f, across));
            }
        }
        auto const burn = [&](glm::vec3 where, int seed) {
            for (int i = 0; i < 6; ++i) {
                float const k = std::fmod(t * 1.7f + dice(i, seed) + static_cast<float>(i) / 6.0f, 1.0f);
                shine(where + glm::vec3((dice(i, 8) - 0.5f) * 13.0f * (1.0f - k), (dice(i, 9) - 0.5f) * 13.0f, 34.0f * k), glm::vec3(17.0f * (1.0f - k)),
                    k < 0.35f ? Color(1.0f, 0.84f, 0.43f) : Color(1.0f, 0.5f, 0.16f), glm::angleAxis(t * 2.0f + static_cast<float>(i), kUp));
            }
        };
        if (knight.torch)
            burn(hand + kUp * 36.0f, 0);
        for (std::size_t i = 0; i < world.lamps.size(); ++i)
            burn(place(world.lamps[i] - glm::vec2(0.0f, 0.62f), 1.75f), static_cast<int>(i) + 1);
        // Where to go: the gold, then the way out.
        if (world.phase == crypt::Phase::Playing)
            shine(place(knight.gold ? world.start : world.gold, 2.9f + 0.15f * std::sin(t * 4.0f)), glm::vec3(26.0f), Color(1.0f, 0.8f, 0.25f), glm::angleAxis(t * 2.0f, kUp) * glm::angleAxis(0.78f, across));
        for (Bit& bit : game.bits) {
            bit.left -= dt;
            bit.speed.z -= 900.0f * dt;
            bit.at += bit.speed * dt;
            if (bit.at.z < 0.0f) {
                bit.at.z = 0.0f;
                bit.speed *= glm::vec3(0.5f, 0.5f, -0.3f);
            }
            shining.add({ .position = bit.at, .size = glm::vec3(bit.size * std::clamp(bit.left * 3.0f, 0.0f, 1.0f)), .color = bit.color, .specular = 0.0f, .surface = Surface::Flat });
        }
        std::erase_if(game.bits, [](Bit const& bit) { return bit.left <= 0.0f; });
        *sys.get<CuboidChunk>(game.glow) = shining;

        // ---- the camera
        game.look += (knight.at + knight.way * 0.8f - game.look) * std::min(dt * 4.0f, 1.0f);
        game.shake = std::max(game.shake - dt * 2.5f, 0.0f);
        game.red = std::max(game.red - dt * 1.6f, 0.0f);
        glm::vec3 const eye = place(game.look + glm::vec2(0.0f, game.tall ? 8.0f : 7.0f), game.tall ? 15.5f : 11.5f) + kUp * (14.0f * game.shake * std::sin(t * 70.0f));
        glm::vec3 const way = place(game.look, 0.8f) - eye;
        put(game.camera, eye, facing({ 0.0f, -1.0f }));
        sys.get<components3d::Camera>(game.camera)->pitch = glm::degrees(std::atan2(-way.z, glm::length(glm::vec2(way))));
        sys.resource<renderer::Environment>()->vignette = 0.35f + 0.6f * game.red;

        // ---- what is written
        float wide = 0.0f, high = 0.0f;
        {
            auto window = sys.resource<renderer::WindowInfo>();
            wide = static_cast<float>(window->width);
            high = static_cast<float>(window->height);
        }
        float const unit = std::min(wide, high) / 100.0f;
        auto const say = [&](ecs::entity what, std::string const& text, glm::vec2 at, float size, Color color) {
            auto& one = sys.get<components2d::Text>(what);
            one->content = text;
            one->size = size * unit;
            one->color = color;
            sys.get<ecs::Transform>(what)->set_local_position({ at.x * wide, at.y * high, 0.0f });
        };
        Color const white(0.95f, 0.95f, 1.0f), grey(0.6f, 0.64f, 0.75f), gold(1.0f, 0.82f, 0.35f), red(1.0f, 0.38f, 0.33f), blue(0.5f, 0.75f, 1.0f);
        bool const playing = world.phase == crypt::Phase::Playing, shows = world.knight_shows();
        bool const chased = std::ranges::any_of(world.skeletons, [](auto const& one) { return one.mind == crypt::Mind::Chase; });
        say(game.goal, playing ? knight.gold ? "Get out!" : "Steal the gold" : "", { 0.5f, 0.045f }, 4.6f, gold);
        say(game.plate, !playing ? "" : chased ? "They saw you" : shows ? "In the light: seen from afar" : "In the dark: hidden", { 0.5f, 0.11f }, 3.0f, chased ? red : shows ? gold : blue);
        say(game.health, playing ? "Health " + std::to_string(knight.health) + " / 3" : "", { 0.03f, 0.045f }, 3.0f, knight.health > 1 ? white : red);
        say(game.keys, playing && !game.demo ? world.breakable() ? "Space: break the wall" : "Move: ZQSD / WASD or arrows    Shift: run    Space: strike    H: torch" : "", { 0.5f, 0.94f }, 2.5f, grey);
        char line[64];
        std::snprintf(line, sizeof line, "%.1f s, %d of %zu down", static_cast<double>(world.time), world.down, world.skeletons.size());
        say(game.title, playing ? "" : world.phase == crypt::Phase::Won ? "You made it" : "Caught", { 0.5f, 0.36f }, 11.0f, world.phase == crypt::Phase::Won ? gold : red);
        say(game.below, playing ? "" : std::string(line) + (game.demo ? "" : "    Enter: again"), { 0.5f, 0.5f }, 3.6f, white);
    }
};

struct CryptGame : GameInterface {
    void on_init(ecs::registry& reg) override
    {
        auto& game = reg.emplace_resource<Crypt>();
        crypt::World const& world = game.world;
        game.demo = std::getenv("CRYPT_DEMO") != nullptr;
        game.tall = std::getenv("CRYPT_TALL") != nullptr;
        game.look = world.knight.at;
        if (auto window = reg.resource<renderer::WindowInfo>(); window.is_valid()) {
            window->width = game.tall ? 1080 : 1280;
            window->height = game.tall ? 1920 : 800;
            window->title = "Crypt";
            window->clear_color = Color(0.02f, 0.025f, 0.05f);
        }
        if (auto environment = reg.resource<renderer::Environment>(); environment.is_valid()) {
            environment->filmic = true;
            environment->exposure = 1.0f;
            environment->specular_strength = 0.35f;
            environment->ground_light = Color(0.6f, 0.6f, 0.7f);
            environment->ambient_occlusion = 0.8f;
            environment->occlusion_radius = 60.0f;
            environment->antialias = true;
            environment->detailed = true;
            environment->bloom = 0.6f;
            environment->saturation = 1.1f;
            environment->contrast = 1.1f;
        }
        std::string const folder = "./games/crypt/";
        auto store = reg.resource<assets::AssetStore>();
        auto const thing = [&](glm::vec3 where, glm::quat turned = { 1.0f, 0.0f, 0.0f, 0.0f }) {
            ecs::entity const entity = reg.create_entity();
            reg.emplace_component<ecs::GlobalTransform>(entity);
            auto& transform = reg.emplace_component<ecs::Transform>(entity);
            transform.set_local_position(where);
            transform.set_local_rotation(turned);
            reg.emplace_component<components2d::Visibility>(entity);
            return entity;
        };
        auto const piece = [&](std::string const& name, glm::vec3 where, glm::vec2 way = { 0.0f, 1.0f }, glm::vec3 size = glm::vec3(1.0f), bool shadow = true) {
            ecs::entity const entity = thing(where, facing(way));
            reg.get_components<ecs::Transform>()[entity]->set_local_scale(size);
            components3d::MeshRenderer mesh;
            mesh.model = store->register_asset<assets::ModelAsset>(folder + name + ".glb", 40.0f);
            mesh.rotation = { 0.0f, 180.0f, 0.0f };
            mesh.scale = kMeter;
            mesh.specular = 0.3f;
            mesh.shadow = shadow;
            reg.emplace_component<components3d::MeshRenderer>(entity, mesh);
            return entity;
        };
        auto const actor = [&](std::string const& name, glm::vec2 at) {
            ecs::entity const entity = piece(name, place(at));
            reg.emplace_component<components3d::SkeletalAnimation>(entity, components3d::SkeletalAnimation{ .fade = 0.15f });
            reg.emplace_component<components3d::Pose>(entity);
            reg.emplace_component<components3d::BoneRotations>(entity);
            return entity;
        };
        auto const lamp = [&](glm::vec3 where, float range) {
            ecs::entity const entity = thing(where);
            Light one{ .type = Light::Type::Point, .color = Color(1.0f, 0.62f, 0.32f), .intensity = 0.0f, .range = range * kMeter };
            one.shadows = true;
            reg.emplace_component<Light>(entity, one);
            return entity;
        };

        // The room: its ground, its walls, a pillar where they meet.
        for (int y = 0; y < crypt::kDeep; ++y)
            for (int x = 0; x < crypt::kWide; ++x)
                piece(dice(x, y + 20) > 0.75f ? "floor_tile_large_rocks" : "floor_tile_large", place(crypt::World::middle({ x, y }), -0.05f), { 0.0f, 1.0f }, glm::vec3(1.0f), false);
        for (int y = 0; y <= crypt::kDeep; ++y)
            for (int x = 0; x <= crypt::kWide; ++x)
                piece("pillar", place(glm::vec2(static_cast<float>(x), static_cast<float>(y)) * crypt::kTile), { 0.0f, 1.0f }, { 1.0f, 1.0f, kHigh + 0.04f });
        for (crypt::Wall const& wall : world.walls) {
            glm::vec2 const way = wall.along_x ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f);
            game.walls.push_back(piece(wall.cracked ? "wall_cracked" : "wall", place(wall.center), way, { 1.0f, 1.0f, kHigh }));
            // The camera itself where there is none.
            game.rubble.push_back(wall.cracked ? piece("rubble_large", place(wall.center), way, glm::vec3(0.42f, 0.42f, 0.16f)) : ecs::entity(0, 0));
        }
        for (glm::vec2 const at : world.lamps) {
            piece("torch_mounted", place(at - glm::vec2(0.0f, 0.88f), 1.25f), { 0.0f, 1.0f }, glm::vec3(1.0f), false);
            game.lamps.push_back(lamp(place(at, 2.2f), 7.5f));
        }
        using glm::vec2;
        piece("barrel_large_decorated", place({ 6.9f, 18.8f }));
        piece("crates_stacked", place({ 22.3f, 18.5f }));
        piece("box_large", place({ 1.6f, 1.6f }), { 0.5f, 1.0f });
        piece("barrel_large_decorated", place({ 14.4f, 5.5f }));
        piece("banner_patternA_red", place({ 10.0f, 0.02f }, -0.4f), { 0.0f, 1.0f }, glm::vec3(1.0f, 1.0f, 0.7f));
        piece("chest_box", place(world.gold));
        game.lid = piece("chest_lid", place(world.gold));
        game.coins = piece("coin_stack_large", place(world.gold, 0.15f), { 0.0f, 1.0f }, glm::vec3(0.75f), false);

        game.knight = actor("knight_free", world.knight.at);
        game.hand = thing({ 0.0f, 0.0f, 0.0f });
        reg.emplace_component<components3d::AttachToBone>(game.hand).bone = "handslot.r";
        reg.get_components<ecs::GlobalTransform>()[game.hand]->_parent = game.knight;
        game.torch = piece("torch_lit", place(world.knight.at), { 0.0f, 1.0f }, glm::vec3(0.85f), false);
        game.light = lamp(place(world.knight.at, 2.0f), 8.5f);
        for (crypt::Skeleton const& one : world.skeletons)
            game.skeletons.push_back(actor("skeleton_warrior", one.at));
        game.glow = thing({ 0.0f, 0.0f, 0.0f });
        reg.emplace_component<CuboidChunk>(game.glow);
        reg.emplace_component<components3d::NotOccluding>(game.glow);
        reg.emplace_component<Light>(thing({ 0.0f, 0.0f, 0.0f }), Light{ .type = Light::Type::Ambient, .color = Color(0.42f, 0.55f, 0.95f), .intensity = 0.2f });

        game.camera = thing({ 0.0f, 0.0f, 0.0f });
        auto& camera = reg.emplace_component<components3d::Camera>(game.camera);
        camera.distance = 0.0f;
        camera.fov = game.tall ? 50.0f : 45.0f;
        camera.near_plane = 20.0f;
        camera.far_plane = 6000.0f;
        for (ecs::entity& one : game.rubble)
            if (one == ecs::entity(0, 0))
                one = game.camera;

        renderer::AssetId const font = store->register_asset<assets::FontAsset>(folder + "Inter-Bold.ttf");
        for (ecs::entity *one : { &game.plate, &game.goal, &game.keys, &game.health, &game.title, &game.below }) {
            *one = thing({ 0.0f, 0.0f, 0.0f });
            reg.emplace_component<components2d::Text>(*one, components2d::Text{ .content = "", .font = font, .align = one == &game.health ? components2d::Text::Align::Left : components2d::Text::Align::Center });
        }
        for (char const *name : { "step0", "step1", "step2", "step3", "step4", "bones0", "bones1", "bones2", "whoosh", "wall_down", "crate0", "crate1", "shine", "error", "click", "start", "blast0" })
            game.sounds.emplace(name, store->register_asset<assets::SoundAsset>(folder + name + ".wav"));
    }
};

extern "C" std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<CryptGame>();
    game->name = "Crypt";
    return game;
}
