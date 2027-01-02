#include "Rules.hpp"
#include "animation/Pose.hpp"
#include "audio/SoundQueue.hpp"
#include "components/Collider3D.hpp"
#include "components/GlobalTransform.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ecs/Declare.hpp"
#include "ecs/EngineState.hpp"
#include "game/GameInterface.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Environment.hpp"
#include "graphics/ParticleEffects.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "physics/Contact3DEvent.hpp"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <string>

// The pictures, the sounds and the menus of crypt (Rules.hpp).
// CRYPT_DEMO: it plays by itself, as many crypts as that says, then closes.
// CRYPT_LEVEL, CRYPT_SEED: the crypt to start from, the number they are made from.
// CRYPT_TALL: a picture as high as a phone's.
namespace {

using renderer::Color;
using components3d::CuboidChunk;
using components3d::Light;
using components3d::Surface;
constexpr float kMeter = 78.0f, kHigh = 0.6f; // the walls, for one to see over them
constexpr char const *kBestFile = "./games/crypt/best.txt";
constexpr int kPips = 14;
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

// Who touches whom (Collider3D::channels). The walls stop the two of them in
// Rules.hpp already: they only push what lies around.
namespace channel {
constexpr std::uint32_t kSolid = 1, kBodies = 2;
}

// A block of a cracked wall, not there until the wall breaks.
struct Block {
    ecs::entity entity;
    std::size_t wall;
    glm::vec3 at; // where it was in it
};

enum class Screen { Title, Playing, Paused, Choosing, Over };
// A card to choose from, between two crypts.
struct Card {
    ecs::entity back{ 0, 0 }, name{ 0, 0 }, what{ 0, 0 }, key{ 0, 0 };
};

struct Crypt {
    crypt::World world;
    crypt::Run run;
    Screen screen = Screen::Title;
    std::array<crypt::Boon, 3> offered{};
    int chosen = 0, demo_left = 1, best_gold = 0, best_level = 0;
    bool building = false, record = false;
    std::vector<ecs::entity> made; // of this crypt: gone with it
    std::vector<ecs::entity> loot, pips;
    std::array<Card, 3> cards;
    crypt::Pilot pilot;
    bool demo = false, tall = false;
    float over = 0.0f, shake = 0.0f, stepped = 0.0f, red = 0.0f;
    glm::vec2 look{ 0.0f };
    ecs::entity knight{ 0, 0 }, hand{ 0, 0 }, torch{ 0, 0 }, light{ 0, 0 }, flame{ 0, 0 }, glow{ 0, 0 }, camera{ 0, 0 }, lid{ 0, 0 }, coins{ 0, 0 };
    std::vector<ecs::entity> skeletons, walls, lamps;
    std::vector<Block> blocks;
    float knocked = 0.0f; // since something was last heard to fall
    ecs::entity plate{ 0, 0 }, goal{ 0, 0 }, keys{ 0, 0 }, health{ 0, 0 }, title{ 0, 0 }, below{ 0, 0 }, more{ 0, 0 }, purse{ 0, 0 }, veil{ 0, 0 };
    std::map<std::string, renderer::AssetId> sounds;
};

// The best game so far, kept in a file: its gold, how many crypts.
void read_best(Crypt& game)
{
    std::ifstream file(kBestFile);
    if (!(file >> game.best_gold >> game.best_level))
        game.best_gold = game.best_level = 0;
}
void keep_best(Crypt& game, int crypts)
{
    game.record = game.run.gold > game.best_gold;
    if (!game.record || game.demo)
        return;
    game.best_gold = game.run.gold;
    game.best_level = crypts;
    std::ofstream(kBestFile) << game.best_gold << ' ' << game.best_level << '\n';
}
int asked(char const *name, int otherwise)
{
    char const *said = std::getenv(name);
    int const value = said != nullptr ? std::atoi(said) : 0;
    return value > 0 ? value : otherwise;
}
Color tint_of(crypt::Kind kind)
{
    switch (kind) {
    case crypt::Kind::Runner: return Color(0.62f, 1.0f, 0.68f);
    case crypt::Kind::Brute: return Color(1.0f, 0.5f, 0.42f);
    case crypt::Kind::Guard: break;
    }
    return Color::White;
}

void build(ecs::registry& reg);

}

SYSTEM(CryptSystem,
    ecs::Components<ecs::RdComp<ecs::GlobalTransform>,
        ecs::RWComp<ecs::Transform, components3d::SkeletalAnimation, components3d::BoneRotations, components3d::Camera, components3d::Particles, Light, CuboidChunk, components2d::Text,
        components2d::Rect, components2d::RectStyle, components2d::Visibility, physics::Collider3D, physics::RigidBody3D>>,
    ecs::Resources<ecs::EngineState, Crypt, audio::SoundQueue, renderer::WindowInfo, renderer::Environment, input::ButtonInput<input::KeyCode>, input::ButtonInput<input::MouseButton>>,
    ecs::Events<physics::Contact3DEvent>)
{
    void execute(float dt, Accessor sys, ecs::Command& command) override
    {
        auto held = sys.resource<Crypt>();
        Crypt& game = *held.operator->().operator->();
        crypt::World& world = game.world;

        // Another crypt is on its way: nothing here is still its own.
        if (game.building)
            return;

        // ---- what is asked
        crypt::Input input;
        bool enter = false, leave = false, back = false, smooth = false;
        int pick = 0, across_cards = 0;
        {
            using input::KeyCode;
            auto keys = sys.resource<input::ButtonInput<KeyCode>>();
            auto const down = [&](KeyCode a, KeyCode b) { return keys->pressed(a) || keys->pressed(b) ? 1.0f : 0.0f; };
            auto const hit = [&](KeyCode a, KeyCode b) { return keys->just_pressed(a) || keys->just_pressed(b); };
            input.move = { down(KeyCode::D, KeyCode::Right) - down(KeyCode::A, KeyCode::Left), down(KeyCode::S, KeyCode::Down) - down(KeyCode::W, KeyCode::Up) };
            input.sprint = keys->pressed(KeyCode::LeftShift);
            input.torch = hit(KeyCode::H, KeyCode::F);
            auto mouse = sys.resource<input::ButtonInput<input::MouseButton>>();
            input.strike = hit(KeyCode::Space, KeyCode::E) || mouse->just_pressed(input::MouseButton::Left);
            input.toss = keys->just_pressed(KeyCode::T) || mouse->just_pressed(input::MouseButton::Right);
            enter = hit(KeyCode::Enter, KeyCode::KpEnter) || keys->just_pressed(KeyCode::Space);
            leave = keys->just_pressed(KeyCode::Escape);
            smooth = keys->just_pressed(KeyCode::F);
            back = keys->just_pressed(KeyCode::X);
            across_cards = (hit(KeyCode::D, KeyCode::Right) ? 1 : 0) - (hit(KeyCode::A, KeyCode::Left) ? 1 : 0);
            pick = hit(KeyCode::Num1, KeyCode::Kp1) ? 1 : hit(KeyCode::Num2, KeyCode::Kp2) ? 2 : hit(KeyCode::Num3, KeyCode::Kp3) ? 3 : 0;
        }
        auto state = sys.resource<ecs::EngineState>();
        game.over += state->unscaled_delta_time > 0.0f ? state->fixed_delta_time : 0.0f;
        if (game.demo) {
            // What a player would press: the first card, after having read.
            enter = game.over > (game.screen == Screen::Title ? 1.5f : 2.5f);
            leave = back = false;
            if (game.screen == Screen::Playing)
                input = game.pilot.play(world, dt);
        }
        auto sounds = sys.resource<audio::SoundQueue>();
        auto const go = [&](Screen screen) {
            game.screen = screen;
            game.over = 0.0f;
            sounds->play(game.sounds.at("click"), { .volume = 0.6f });
        };
        // Once this frame is over: the crypt there is goes, run.crypt() comes.
        auto const change = [&](Screen screen) {
            go(screen);
            game.building = true;
            state->time_scale = 1.0f;
            state->between_frames.push_back(build);
        };
        auto const anew = [&] {
            game.run = {};
            game.run.seed = static_cast<std::uint32_t>(asked("CRYPT_SEED", static_cast<int>(std::time(nullptr) % 1000000)));
            game.run.level = std::min(asked("CRYPT_LEVEL", 1), crypt::Run::kLast);
        };
        switch (game.screen) {
        case Screen::Title:
            if (leave)
                state->should_stop = true;
            else if (enter)
                go(Screen::Playing);
            // Not struck with the key that starts.
            input = {};
            break;
        case Screen::Playing:
            if (leave) {
                go(Screen::Paused);
                state->time_scale = 0.0f;
                input = {};
            }
            break;
        case Screen::Paused:
            input = {};
            if (back) {
                anew();
                change(Screen::Title);
                return;
            }
            if (smooth) {
                auto environment = sys.resource<renderer::Environment>();
                environment->render_fps = environment->render_fps > 0.0f ? 0.0f : 60.0f;
            }
            if (leave || enter) {
                go(Screen::Playing);
                state->time_scale = 1.0f;
            }
            break;
        case Screen::Choosing:
            game.chosen = pick > 0 ? pick - 1 : (game.chosen + across_cards + 3) % 3;
            if (game.over > 0.4f && (enter || pick > 0)) {
                if (game.demo && --game.demo_left <= 0) {
                    state->should_stop = true;
                    return;
                }
                game.run.take(game.offered[static_cast<std::size_t>(game.chosen)]);
                change(Screen::Playing);
                return;
            }
            break;
        case Screen::Over:
            if (game.over > 0.6f && (enter || leave)) {
                if (game.demo) {
                    state->should_stop = true;
                    return;
                }
                anew();
                change(leave ? Screen::Title : Screen::Playing);
                return;
            }
            break;
        }
        glm::vec2 const before = world.knight.at;
        world.step(input, game.screen == Screen::Playing ? dt : 0.0f);

        // ---- what happened
        auto const play = [&](std::string const& name, glm::vec2 at, float volume) {
            sounds->play(game.sounds.at(name), place(at, 1.0f), { .volume = volume, .min_distance = 900.0f, .max_distance = 3000.0f });
        };
        auto const fly = [&](glm::vec3 from, particles::Particles const& what) { particles::burst(command, from, what); };
        // Darker than what they come from: particles aren't lit, and it is dark there.
        Color const bone(0.9f, 0.88f, 0.78f), stone(0.5f, 0.5f, 0.56f);
        for (crypt::Event const& event : world.events) {
            using crypt::What;
            int const any = static_cast<int>(world.time * 60.0f);
            switch (event.what) {
            case What::Strike: play("whoosh", event.at, 0.7f); break;
            case What::Hit:
                play("crate0", event.at, 0.9f);
                game.shake = 0.5f;
                fly(place(event.at, 1.2f), particles::sparks(90.0f));
                fly(place(event.at, 1.2f), particles::debris(60.0f, bone, 1.0f));
                break;
            case What::Fall:
                play("bones" + std::to_string(any % 3), event.at, 1.0f);
                game.shake = 0.6f;
                fly(place(event.at, 1.0f), particles::debris(110.0f, bone, 1.0f));
                fly(place(event.at, 0.4f), particles::smoke(120.0f, Color(0.22f, 0.21f, 0.22f, 0.35f)));
                for (std::size_t i = 0; i < world.skeletons.size(); ++i)
                    if (world.skeletons[i].at == event.at)
                        knock_down(sys, game.skeletons[i], event.at - world.knight.at);
                break;
            case What::Break:
                play("wall_down", event.at, 1.0f);
                play("blast0", event.at, 0.6f);
                game.shake = 1.0f;
                {
                    auto rubble = particles::debris(190.0f, stone, 1.0f);
                    rubble.count = 50;
                    fly(place(event.at, 0.8f), rubble);
                    fly(place(event.at, 0.8f), particles::sparks(150.0f));
                    auto cloud = particles::smoke(300.0f, Color(0.17f, 0.18f, 0.25f, 0.5f));
                    cloud.floor = 20.0f;
                    fly(place(event.at, 0.6f), cloud);
                }
                for (std::size_t i = 0; i < world.walls.size(); ++i)
                    if (world.walls[i].center == event.at)
                        crumble(sys, game, i);
                break;
            case What::Seen: play("error", event.at, 0.9f); break;
            case What::Hurt:
                play("crate1", event.at, 1.0f);
                game.shake = 1.0f;
                game.red = 1.0f;
                break;
            case What::Gold:
                play("shine", event.at, 1.0f);
                {
                    // Gold dust, that hangs in the air.
                    auto glitter = particles::sparks(80.0f);
                    glitter.count = 70;
                    glitter.life = { 0.6f, 1.8f };
                    glitter.gravity = 60.0f;
                    glitter.stretch = 0.0f;
                    glitter.shape = particles::Particles::Shape::Soft;
                    glitter.size = { 4.0f, 10.0f };
                    glitter.from = Color(1.0f, 0.85f, 0.35f);
                    glitter.to = Color(1.0f, 0.6f, 0.1f, 0.0f);
                    fly(place(event.at, 0.8f), glitter);
                }
                break;
            case What::Won:
                play("start", event.at, 1.0f);
                game.run.leave(world);
                if (game.run.level < crypt::Run::kLast) {
                    game.offered = game.run.offer();
                    game.chosen = 0;
                    go(Screen::Choosing);
                } else {
                    keep_best(game, crypt::Run::kLast);
                    go(Screen::Over);
                }
                break;
            case What::Lost:
                play("bones0", event.at, 1.0f);
                keep_best(game, game.run.level - 1);
                go(Screen::Over);
                break;
            case What::Toss: play("whoosh", event.at, 0.35f); break;
            case What::Stone:
                play("crate" + std::to_string(any % 2), event.at, 0.6f);
                fly(place(event.at, 0.1f), particles::dust(40.0f, kUp, Color(0.24f, 0.25f, 0.32f, 0.4f)));
                break;
            case What::Coins:
            case What::Heal:
                play("shine", event.at, 0.5f);
                {
                    bool const heals = event.what == What::Heal;
                    auto glitter = particles::sparks(50.0f);
                    glitter.count = 24;
                    glitter.gravity = 40.0f;
                    glitter.stretch = 0.0f;
                    glitter.shape = particles::Particles::Shape::Soft;
                    glitter.size = { 4.0f, 9.0f };
                    glitter.from = heals ? Color(1.0f, 0.35f, 0.4f) : Color(1.0f, 0.85f, 0.35f);
                    glitter.to = heals ? Color(0.9f, 0.1f, 0.2f, 0.0f) : Color(1.0f, 0.6f, 0.1f, 0.0f);
                    fly(place(event.at, 0.5f), glitter);
                }
                break;
            case What::Torch: play("click", event.at, 0.8f); break;
            }
        }
        crypt::Knight const& knight = world.knight;
        game.stepped += knight.speed * dt;
        if (game.stepped > 1.25f) {
            game.stepped = 0.0f;
            play("step" + std::to_string(static_cast<int>(world.time * 10.0f) % 5), knight.at, knight.speed > 3.0f ? 0.8f : 0.3f);
            if (knight.speed > 3.0f)
                fly(place(knight.at, 0.08f), particles::dust(18.0f, kUp, Color(0.24f, 0.25f, 0.32f, 0.35f)));
        }

        // ---- what falls is heard
        game.knocked += dt;
        if (auto contacts = sys.event<physics::Contact3DEvent>(); contacts.is_valid() && game.knocked > 0.07f)
            for (physics::Contact3DEvent const& contact : contacts->read())
                if (contact.impulse > 260.0f) {
                    game.knocked = 0.0f;
                    play(static_cast<int>(contact.impulse) % 2 ? "crate0" : "crate1", glm::vec2(contact.point) / kMeter, std::clamp(contact.impulse / 1800.0f, 0.12f, 0.7f));
                    break;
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
        sys.get<physics::RigidBody3D>(game.knight)->linear_velocity = dt > 0.0f ? place(knight.at - before) / dt : glm::vec3(0.0f);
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
        }
        put(game.lid, place(world.gold + glm::vec2(0.0f, -0.56f), 0.5f), glm::angleAxis(knight.gold ? 1.7f : 0.0f, across));
        show(game.coins, !knight.gold);

        for (std::size_t i = 0; i < world.loot.size(); ++i)
            show(game.loot[i], !world.loot[i].taken && !world.loot[i].heals);

        // ---- the skeletons, what shines
        CuboidChunk shining;
        auto const shine = [&](glm::vec3 at, glm::vec3 size, Color color, glm::quat turned = { 1.0f, 0.0f, 0.0f, 0.0f }) {
            shining.add({ .position = at, .size = size, .color = color, .specular = 0.0f, .surface = Surface::Glow, .rotation = turned });
        };
        for (std::size_t i = 0; i < world.skeletons.size(); ++i) {
            crypt::Skeleton const& one = world.skeletons[i];
            glm::quat turned = facing(one.way);
            using crypt::Mind;
            // Down, it is the physics' (knock_down).
            if (one.mind == Mind::Down) {
                act(game.skeletons[i], Calm, 0.0f);
                continue;
            }
            if (one.mind == Mind::Stunned) {
                turned = turned * glm::angleAxis(0.25f * std::sin(one.since * 18.0f) * std::exp(-one.since * 2.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                act(game.skeletons[i], Idle, 0.4f);
            } else {
                act(game.skeletons[i], one.speed > 3.0f ? Run : one.speed > 0.0f ? Walk : Calm, one.speed > 3.0f ? 1.0f : one.speed > 0.0f ? one.speed * 0.75f : 1.0f);
            }
            put(game.skeletons[i], place(one.at), turned);
            sys.get<physics::RigidBody3D>(game.skeletons[i])->linear_velocity = glm::vec3(one.way * one.speed, 0.0f) * kMeter;
            glm::vec2 const side{ one.way.y, -one.way.x };
            float const big = crypt::traits(one.kind).size;
            Color const calm = one.kind == crypt::Kind::Brute ? Color(1.0f, 0.6f, 0.2f) : one.kind == crypt::Kind::Runner ? Color(0.4f, 1.0f, 0.45f) : Color(0.5f, 0.9f, 1.0f);
            Color const eyes = one.mind == Mind::Chase ? Color(1.0f, 0.25f, 0.2f) : calm;
            for (float const k : { -1.0f, 1.0f })
                shine(place(one.at) + glm::vec3(one.way * 41.0f + side * (k * 13.0f), 112.0f) * big, glm::vec3(9.0f, 10.0f, 5.0f) * big, eyes, facing(one.way));
            // What it thinks, over its head: an exclamation mark, or how much it has made out.
            glm::vec3 const over = place(one.at, 1.9f + 1.1f * big);
            if (one.mind == Mind::Chase) {
                shine(over + kUp * 16.0f, { 14.0f, 40.0f, 14.0f }, Color(1.0f, 0.3f, 0.25f));
                shine(over, { 14.0f, 11.0f, 14.0f }, Color(1.0f, 0.3f, 0.25f));
            } else if (one.notice > 0.05f || one.mind == Mind::Look) {
                float const full = std::max(one.notice, 0.12f);
                shine(over, glm::vec3(20.0f + 24.0f * full), Color(1.0f, 0.8f, 0.3f), glm::angleAxis(t * 3.0f, kUp) * glm::angleAxis(0.8f, across));
            }
        }
        // The flame of the knight's own leans as it runs.
        put(game.flame, hand + kUp * 36.0f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        show(game.flame, knight.torch);
        glm::vec3& wind = sys.get<components3d::Particles>(game.flame)->wind;
        wind = glm::mix(glm::vec3(-knight.way * knight.speed * 14.0f, 0.0f), wind, std::exp(-6.0f * dt));
        // Where to go: the gold, then the way out.
        bool const playing = game.screen == Screen::Playing;
        if (playing)
            shine(place(knight.gold ? world.start : world.gold, 2.9f + 0.15f * std::sin(t * 4.0f)), glm::vec3(26.0f), Color(1.0f, 0.8f, 0.25f), glm::angleAxis(t * 2.0f, kUp) * glm::angleAxis(0.78f, across));
        // And which way that is, at the feet of the knight, when it is far.
        glm::vec2 const goal = (knight.gold ? world.start : world.gold) - knight.at;
        if (float const far = glm::length(goal); playing && far > 6.0f)
            for (int i = 0; i < 3; ++i)
                shine(place(knight.at + goal / far * (1.15f + 0.22f * static_cast<float>(i)), 0.06f), glm::vec3(13.0f - 3.0f * static_cast<float>(i), 13.0f - 3.0f * static_cast<float>(i), 3.0f), Color(1.0f, 0.8f, 0.25f), facing(goal / far));
        for (crypt::Loot const& one : world.loot)
            if (one.heals && !one.taken) {
                glm::quat const turned = glm::angleAxis(t * 1.5f, kUp);
                glm::vec3 const at = place(one.at, 0.55f + 0.06f * std::sin(t * 3.0f));
                shine(at, { 34.0f, 11.0f, 11.0f }, Color(1.0f, 0.25f, 0.3f), turned);
                shine(at, { 11.0f, 11.0f, 34.0f }, Color(1.0f, 0.25f, 0.3f), turned);
            }
        for (crypt::Stone const& one : world.stones) {
            float const gone = one.since / crypt::Stone::kFlies;
            shining.add({ .position = place(glm::mix(one.from, one.to, gone), 1.2f * (1.0f - gone) + 3.2f * gone * (1.0f - gone)), .size = glm::vec3(16.0f), .color = Color(0.6f, 0.62f, 0.7f), .specular = 0.1f, .rotation = glm::angleAxis(t * 12.0f, across) });
        }
        *sys.get<CuboidChunk>(game.glow) = shining;

        // ---- the camera
        game.look += (knight.at + knight.way * 0.8f - game.look) * std::min(dt * 4.0f, 1.0f);
        game.shake = std::max(game.shake - dt * 2.5f, 0.0f);
        game.red = std::max(game.red - dt * 1.6f, 0.0f);
        // Behind the title, it strolls over the crypt.
        if (game.screen == Screen::Title)
            game.look = glm::vec2(world.wide, world.deep) * crypt::kTile * 0.5f + glm::vec2(5.0f * std::sin(t * 0.13f), 3.0f * std::cos(t * 0.17f));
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
        bool const shows = world.knight_shows(), title = game.screen == Screen::Title, paused = game.screen == Screen::Paused, choosing = game.screen == Screen::Choosing, over = game.screen == Screen::Over;
        bool const chased = std::ranges::any_of(world.skeletons, [](auto const& one) { return one.mind == crypt::Mind::Chase; });
        auto const number = [](int value) { return std::to_string(value); };
        say(game.goal, playing ? knight.gold ? "Get out!" : "Steal the gold" : "", { 0.5f, 0.045f }, 4.6f, gold);
        say(game.plate, !playing ? "" : chased ? "They saw you" : shows ? "In the light: seen from afar" : "In the dark: hidden", { 0.5f, 0.11f }, 3.0f, chased ? red : shows ? gold : blue);
        say(game.health, playing ? "Crypt " + number(world.level) + " / " + number(crypt::Run::kLast) : "", { 0.03f, 0.04f }, 3.0f, white);
        say(game.purse, playing ? number(game.run.gold + world.coins) + " gold" : "", { 0.97f, 0.04f }, 3.0f, gold);
        say(game.keys, playing && !game.demo ? advice(world) : "", { 0.5f, 0.94f }, 2.5f, white);

        // The health, then the stones: a mark for each.
        int const marks = playing ? std::min(world.gear.most + world.gear.stones, kPips) : 0;
        for (int i = 0; i < kPips; ++i) {
            ecs::entity const pip = game.pips[static_cast<std::size_t>(i)];
            bool const heart = i < world.gear.most;
            int const nth = heart ? i : i - world.gear.most;
            bool const has = nth < (heart ? knight.health : knight.stones);
            show(pip, i < marks);
            auto& one = sys.get<components2d::Rect>(pip);
            one->size = glm::vec2(heart ? 2.6f : 1.8f) * unit;
            one->color = has ? heart ? red : Color(0.7f, 0.74f, 0.85f) : Color(0.16f, 0.17f, 0.24f, 0.8f);
            sys.get<components2d::RectStyle>(pip)->radius = (heart ? 0.7f : 0.9f) * unit;
            sys.get<ecs::Transform>(pip)->set_local_position({ 0.03f * wide + (1.4f + static_cast<float>(nth) * (heart ? 3.3f : 2.5f)) * unit, 0.04f * high + (heart ? 6.2f : 9.6f) * unit, 0.0f });
        }

        // ---- the menus, over a darker picture
        show(game.veil, !playing);
        {
            auto& veil = sys.get<components2d::Rect>(game.veil);
            veil->size = { wide, high };
            sys.get<ecs::Transform>(game.veil)->set_local_position({ wide * 0.5f, high * 0.5f, 0.0f });
            veil->color = Color(0.01f, 0.012f, 0.03f, title ? 0.45f : 0.68f);
        }
        std::string head, line, last;
        Color shade = gold;
        if (title) {
            head = "CRYPT";
            line = "Eight crypts, one knight. Take the gold, get out, and mind the light.";
            last = game.demo ? "" : (game.best_gold > 0 ? "Best: " + number(game.best_gold) + " gold, " + number(game.best_level) + " crypts\n" : std::string()) + "Enter: play      Escape: quit";
        } else if (paused) {
            head = "Paused";
            line = "ZQSD / WASD: move    Shift: run    Space: strike    H: torch    T: throw a stone";
            last = std::string("Enter: go on      X: give up\nF: ") + (sys.resource<renderer::Environment>()->render_fps > 0.0f ? "as smooth as it can (on)" : "as smooth as it can (off)");
            shade = white;
        } else if (choosing) {
            head = "Crypt " + number(world.level) + " emptied";
            line = number(world.coins) + " gold" + (world.seen == 0 ? ", and " + number(crypt::Run::kUnseen) + " for not being seen" : "") + "      " + number(game.run.gold) + " in all";
            last = "1, 2, 3, or the arrows and Enter";
        } else if (over) {
            bool const won = world.phase == crypt::Phase::Won;
            head = won ? "All eight are yours" : "Caught";
            shade = won ? gold : red;
            line = (won ? std::string() : "In crypt " + number(world.level) + ", with ") + number(game.run.gold) + " gold" + (won ? "" : " brought out") + (game.record ? "      Your best!" : "");
            last = "Enter: a new game      Escape: title";
        }
        float const top = choosing ? 0.13f : 0.3f;
        say(game.title, head, { 0.5f, top }, title ? 17.0f : 10.0f, shade);
        say(game.below, line, { 0.5f, top + (title ? 0.22f : 0.15f) }, 3.2f, white);
        say(game.more, game.demo ? "" : last, { 0.5f, choosing ? 0.84f : 0.68f }, 3.0f, grey);
        glm::vec2 const card = glm::vec2(game.tall ? 30.0f : 44.0f, 30.0f) * unit;
        for (int i = 0; i < 3; ++i) {
            Card const& one = game.cards[static_cast<std::size_t>(i)];
            bool const mine = i == game.chosen;
            crypt::BoonText const& text = crypt::kBoons[static_cast<std::size_t>(game.offered[static_cast<std::size_t>(i)])];
            glm::vec2 const middle(0.5f + static_cast<float>(i - 1) * (card.x + 3.0f * unit) / wide, 0.46f);
            show(one.back, choosing);
            auto& back_ = sys.get<components2d::Rect>(one.back);
            back_->size = card;
            back_->color = mine ? Color(0.16f, 0.18f, 0.32f, 0.96f) : Color(0.07f, 0.08f, 0.15f, 0.92f);
            auto& style = sys.get<components2d::RectStyle>(one.back);
            style->radius = 2.0f * unit;
            style->border = (mine ? 0.5f : 0.2f) * unit;
            style->border_color = mine ? gold : Color(0.25f, 0.28f, 0.42f);
            sys.get<ecs::Transform>(one.back)->set_local_position({ middle.x * wide, middle.y * high + card.y * 0.5f, 0.0f });
            auto const under = [&](float units) { return glm::vec2(middle.x, middle.y + units * unit / high); };
            say(one.key, choosing ? number(i + 1) : "", under(3.0f), 3.0f, grey);
            say(one.name, choosing ? text.name : "", under(9.0f), 4.6f, mine ? gold : white);
            say(one.what, choosing ? text.what : "", under(18.0f), game.tall ? 1.6f : 2.2f, white);
        }
    }

private:
    // What to do now, for who doesn't know: one line at a time.
    static std::string advice(crypt::World& world)
    {
        using crypt::Kind;
        crypt::Knight const& knight = world.knight;
        if (world.breakable() != nullptr)
            return "Space: break the cracked wall (they will hear it)";
        for (crypt::Skeleton const& one : world.skeletons)
            if ((one.mind == crypt::Mind::Patrol || one.mind == crypt::Mind::Look) && glm::distance(one.at, knight.at) < 6.0f && world.clear(one.at, knight.at))
                return world.level == 1 ? "It hasn't seen you: Space, from behind, and it falls" : one.kind == Kind::Brute ? "A brute: several blows, or go around it" : "";
        if (world.time < 7.0f) {
            if (world.level == 1)
                return "Move: ZQSD / WASD or arrows      Shift: run, but they hear it";
            auto const there = [&](Kind kind) { return std::ranges::any_of(world.skeletons, [&](auto const& one) { return one.kind == kind; }); };
            if (world.level >= 4 && there(Kind::Brute))
                return "The big red ones take several blows, and hit twice as hard";
            if (there(Kind::Runner))
                return "The small green ones hear well, and run as fast as you";
        }
        if (world.level == 1)
            return world.time < 14.0f ? knight.torch ? "H: put your torch out, the dark hides you" : "In the dark they only see you from close by" : world.time < 24.0f ? "T: throw a stone, they go where it falls" : "";
        return "";
    }

    // Somewhere else, and still.
    static void lay(Accessor& sys, ecs::entity what, glm::vec3 where, glm::quat turned)
    {
        auto& transform = sys.get<ecs::Transform>(what);
        transform->set_local_position(where);
        transform->set_local_rotation(turned);
        auto& body = sys.get<physics::RigidBody3D>(what);
        body->linear_velocity = body->angular_velocity = glm::vec3(0.0f);
        body->wake_up();
    }

    // From then on it falls like any other thing.
    static void knock_down(Accessor& sys, ecs::entity who, glm::vec2 away)
    {
        glm::vec2 const way = glm::normalize(away + glm::vec2(1e-4f));
        auto& body = sys.get<physics::RigidBody3D>(who);
        body->type = physics::RigidBody3D::Type::Dynamic;
        body->linear_velocity = glm::vec3(way * 230.0f, 150.0f);
        body->angular_velocity = glm::cross(kUp, glm::vec3(way, 0.0f)) * 4.5f;
        body->wake_up();
        sys.get<physics::Collider3D>(who)->channels = channel::kSolid;
    }

    // The wall is no more; its blocks are, where they were in it, thrown away
    // from the knight.
    static void crumble(Accessor& sys, Crypt& game, std::size_t wall)
    {
        sys.get<physics::Collider3D>(game.walls[wall])->channels = 0;
        glm::vec2 const way = glm::normalize(game.world.walls[wall].center - game.world.knight.at + glm::vec2(1e-4f));
        int i = 0;
        for (Block const& block : game.blocks) {
            if (block.wall != wall)
                continue;
            ++i;
            sys.get<components2d::Visibility>(block.entity)->visible = true;
            sys.get<physics::Collider3D>(block.entity)->channels = channel::kSolid | channel::kBodies;
            auto& body = sys.get<physics::RigidBody3D>(block.entity);
            body->type = physics::RigidBody3D::Type::Dynamic;
            lay(sys, block.entity, block.at, facing(game.world.walls[wall].along_x ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f)));
            float const near = 1.0f - std::min(glm::distance(glm::vec2(block.at), game.world.walls[wall].center * kMeter) / (2.0f * kMeter), 1.0f);
            body->linear_velocity = glm::vec3(way * (120.0f + 380.0f * near), 60.0f + 160.0f * dice(i, 3));
            body->angular_velocity = glm::vec3(dice(i, 4) - 0.5f, dice(i, 5) - 0.5f, dice(i, 6) - 0.5f) * 8.0f;
        }
    }
};

namespace {

// The crypt of game.run, in the place of the one there was.
void build(ecs::registry& reg)
{
    auto held = reg.resource<Crypt>();
    Crypt& game = *held.operator->().operator->();
    for (ecs::entity const one : game.made)
        reg.delete_entity(one);
    for (auto *list : { &game.made, &game.skeletons, &game.walls, &game.lamps, &game.loot })
        list->clear();
    game.blocks.clear();
    game.world = game.run.crypt();
    game.pilot = {};
    game.over = game.shake = game.stepped = game.red = 0.0f;
    game.building = false;
    crypt::World const& world = game.world;
    game.look = world.knight.at;
    std::string const folder = "./games/crypt/";
    auto store = reg.resource<assets::AssetStore>();
    auto const thing = [&](glm::vec3 where, glm::quat turned = { 1.0f, 0.0f, 0.0f, 0.0f }) {
        ecs::entity const entity = reg.create_entity();
        game.made.push_back(entity);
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
    auto const actor = [&](std::string const& name, glm::vec2 at, float size = 1.0f) {
        ecs::entity const entity = piece(name, place(at), { 0.0f, 1.0f }, glm::vec3(size));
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

    auto const flame = [&](glm::vec3 where) {
        ecs::entity const entity = thing(where);
        auto& fire = reg.emplace_component<components3d::Particles>(entity, particles::fire(46.0f));
        fire.seed = static_cast<std::uint32_t>(entity);
        return entity;
    };

    // Solid for the physics: `half` of its size, in meters; standing on its place.
    auto const solid = [&](ecs::entity what, glm::vec3 half, std::uint32_t channels) -> physics::Collider3D& {
        auto& collider = reg.emplace_component<physics::Collider3D>(what, physics::Collider3D::box(half * kMeter));
        collider.offset = { 0.0f, 0.0f, half.z * kMeter };
        collider.channels = channels;
        return collider;
    };
    auto const loose = [&](std::string const& name, glm::vec3 where, glm::vec3 half, float mass, glm::vec2 way = { 0.0f, 1.0f }) {
        ecs::entity const entity = piece(name, where, way);
        solid(entity, half, channel::kSolid | channel::kBodies);
        reg.emplace_component<physics::RigidBody3D>(entity).mass = mass;
    };
    auto const body = [&](ecs::entity who) {
        auto& collider = reg.emplace_component<physics::Collider3D>(who, physics::Collider3D::box(glm::vec3(0.38f, 0.28f, 0.95f) * kMeter));
        collider.offset = { 0.0f, 0.0f, 0.95f * kMeter };
        collider.channels = channel::kBodies;
        collider.friction = 0.6f;
        reg.emplace_component<physics::RigidBody3D>(who).type = physics::RigidBody3D::Type::Kinematic;
    };

    // The room: its ground, its walls, a pillar where they meet.
    for (int y = 0; y < world.deep; ++y)
        for (int x = 0; x < world.wide; ++x)
            piece(dice(x, y + 20) > 0.75f ? "floor_tile_large_rocks" : "floor_tile_large", place(crypt::World::middle({ x, y }), -0.05f), { 0.0f, 1.0f }, glm::vec3(1.0f), false);
    for (int y = 0; y <= world.deep; ++y)
        for (int x = 0; x <= world.wide; ++x)
            piece("pillar", place(glm::vec2(static_cast<float>(x), static_cast<float>(y)) * crypt::kTile), { 0.0f, 1.0f }, { 1.0f, 1.0f, kHigh + 0.04f });
    for (crypt::Wall const& wall : world.walls) {
        glm::vec2 const way = wall.along_x ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f);
        game.walls.push_back(piece(wall.cracked ? "wall_cracked" : "wall", place(wall.center), way, { 1.0f, 1.0f, kHigh }));
        solid(game.walls.back(), { 2.0f, 0.5f, 2.0f * kHigh }, channel::kSolid);
        if (!wall.cracked)
            continue;
        // The blocks it falls in: six wide, four high.
        glm::vec3 const half = glm::vec3(3.0f / 6.0f, 0.7f, 4.0f * kHigh / 4.0f) * 0.5f;
        for (int i = 0; i < 24; ++i) {
            float const along = (static_cast<float>(i % 6) - 2.5f) * half.x * 2.0f;
            glm::vec3 const at = place(wall.center + (wall.along_x ? glm::vec2(along, 0.0f) : glm::vec2(0.0f, along)), static_cast<float>(i / 6) * half.z * 2.0f);
            ecs::entity const block = thing(at, facing(way));
            float const grey = 0.34f + 0.12f * dice(i, 11);
            reg.emplace_component<components3d::Cuboid>(block, components3d::Cuboid{ .size = glm::vec3(half.x, half.z, half.y) * 1.94f * kMeter, .color = Color(grey, grey, grey * 1.12f), .specular = 0.2f, .surface = Surface::Rubble });
            solid(block, half * 0.97f, 0);
            auto& moved = reg.emplace_component<physics::RigidBody3D>(block);
            moved.type = physics::RigidBody3D::Type::Static;
            moved.mass = 1.5f;
            reg.get_components<components2d::Visibility>()[block]->visible = false;
            game.blocks.push_back({ block, game.walls.size() - 1, at });
        }
    }
    for (glm::vec2 const at : world.lamps) {
        piece("torch_mounted", place(at - glm::vec2(0.0f, 0.88f), 1.25f), { 0.0f, 1.0f }, glm::vec3(1.0f), false);
        game.lamps.push_back(lamp(place(at, 2.2f), 7.5f));
        flame(place(at - glm::vec2(0.0f, 0.62f), 1.75f));
    }
    // What lies around, in a corner: nothing where there is something to see.
    using glm::vec2;
    glm::vec3 const barrel{ 0.8f, 0.8f, 1.22f };
    if (world.level == 1) {
        loose("barrel_large_decorated", place({ 6.9f, 18.6f }), barrel, 2.0f);
        loose("crates_stacked", place({ 22.3f, 18.3f }), { 1.0f, 1.05f, 1.07f }, 4.0f);
        loose("box_large", place({ 1.8f, 1.9f }), glm::vec3(0.75f), 1.5f, { 0.5f, 1.0f });
        loose("barrel_large_decorated", place({ 14.4f, 5.7f }), barrel, 2.0f);
    } else {
        int const mix = static_cast<int>(game.run.seed % 1000u) + world.level * 37;
        for (int y = 0; y < world.deep; ++y)
            for (int x = 0; x < world.wide; ++x) {
                vec2 const middle = crypt::World::middle({ x, y });
                auto const near = [&](vec2 at) { return glm::distance(at, middle) < 2.2f; };
                float const luck = dice(x + mix, y);
                if (luck > 0.3f || near(world.start) || near(world.gold) || std::ranges::any_of(world.lamps, near) || std::ranges::any_of(world.loot, [&](auto const& one) { return near(one.at); }))
                    continue;
                vec2 const corner = middle + vec2(dice(x, y + mix) > 0.5f ? 0.65f : -0.65f, -0.65f);
                if (luck < 0.12f)
                    loose("barrel_large_decorated", place(corner), barrel, 2.0f);
                else if (luck < 0.22f)
                    loose("box_large", place(corner), glm::vec3(0.75f), 1.5f, { luck * 5.0f - 0.8f, 1.0f });
                else
                    loose("crates_stacked", place(corner), { 1.0f, 1.05f, 1.07f }, 4.0f);
            }
    }
    for (int x = 2; x < world.wide * 4; x += 8)
        piece("banner_patternA_red", place({ static_cast<float>(x), 0.02f }, -0.4f), { 0.0f, 1.0f }, glm::vec3(1.0f, 1.0f, 0.7f));
    for (crypt::Loot const& one : world.loot)
        game.loot.push_back(piece("coin_stack_large", place(one.at), { 0.0f, 1.0f }, glm::vec3(0.5f), false));
    piece("chest_box", place(world.gold));
    game.lid = piece("chest_lid", place(world.gold));
    game.coins = piece("coin_stack_large", place(world.gold, 0.15f), { 0.0f, 1.0f }, glm::vec3(0.75f), false);

    game.knight = actor("knight_free", world.knight.at);
    body(game.knight);
    game.hand = thing({ 0.0f, 0.0f, 0.0f });
    reg.emplace_component<components3d::AttachToBone>(game.hand).bone = "handslot.r";
    reg.get_components<ecs::GlobalTransform>()[game.hand]->_parent = game.knight;
    game.torch = piece("torch_lit", place(world.knight.at), { 0.0f, 1.0f }, glm::vec3(0.85f), false);
    game.light = lamp(place(world.knight.at, 2.0f), 8.5f);
    game.flame = flame(place(world.knight.at, 2.0f));
    for (crypt::Skeleton const& one : world.skeletons) {
        ecs::entity const who = actor("skeleton_warrior", one.at, crypt::traits(one.kind).size);
        reg.get_components<components3d::MeshRenderer>()[who]->tint = tint_of(one.kind);
        body(who);
        game.skeletons.push_back(who);
    }
}

}

struct CryptGame : GameInterface {
    void on_init(ecs::registry& reg) override
    {
        auto& game = reg.emplace_resource<Crypt>();
        game.demo = std::getenv("CRYPT_DEMO") != nullptr;
        game.demo_left = asked("CRYPT_DEMO", 1);
        game.tall = std::getenv("CRYPT_TALL") != nullptr;
        game.run.seed = static_cast<std::uint32_t>(asked("CRYPT_SEED", game.demo ? 1 : static_cast<int>(std::time(nullptr) % 1000000)));
        game.run.level = std::min(asked("CRYPT_LEVEL", 1), crypt::Run::kLast);
        read_best(game);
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
            environment->render_fps = 60.0f;
            environment->detailed = true;
            environment->bloom = 0.6f;
            environment->saturation = 1.1f;
            environment->contrast = 1.1f;
        }
        // What stays from one crypt to the next.
        auto const thing = [&] {
            ecs::entity const entity = reg.create_entity();
            reg.emplace_component<ecs::GlobalTransform>(entity);
            reg.emplace_component<ecs::Transform>(entity);
            reg.emplace_component<components2d::Visibility>(entity);
            return entity;
        };
        reg.emplace_component<physics::Collider3D>(thing(), physics::Collider3D::plane()).channels = channel::kSolid;
        game.glow = thing();
        reg.emplace_component<CuboidChunk>(game.glow);
        reg.emplace_component<components3d::NotOccluding>(game.glow);
        reg.emplace_component<Light>(thing(), Light{ .type = Light::Type::Ambient, .color = Color(0.42f, 0.55f, 0.95f), .intensity = 0.2f });
        game.camera = thing();
        auto& camera = reg.emplace_component<components3d::Camera>(game.camera);
        camera.distance = 0.0f;
        camera.fov = game.tall ? 50.0f : 45.0f;
        camera.near_plane = 20.0f;
        camera.far_plane = 6000.0f;

        std::string const folder = "./games/crypt/";
        auto store = reg.resource<assets::AssetStore>();
        renderer::AssetId const font = store->register_asset<assets::FontAsset>(folder + "Inter-Bold.ttf");
        auto const panel = [&](int layer) {
            ecs::entity const entity = thing();
            reg.emplace_component<components2d::Rect>(entity);
            reg.emplace_component<components2d::RectStyle>(entity);
            reg.emplace_component<components2d::Layer>(entity).order = layer;
            return entity;
        };
        using Align = components2d::Text::Align;
        auto const text = [&](int layer, Align align = Align::Center) {
            ecs::entity const entity = thing();
            reg.emplace_component<components2d::Text>(entity, components2d::Text{ .content = "", .font = font, .align = align });
            reg.emplace_component<components2d::Layer>(entity).order = layer;
            return entity;
        };
        for (ecs::entity *one : { &game.plate, &game.goal, &game.keys })
            *one = text(0);
        game.health = text(0, Align::Left);
        game.purse = text(0, Align::Right);
        for (int i = 0; i < kPips; ++i)
            game.pips.push_back(panel(0));
        game.veil = panel(1);
        for (Card& card : game.cards)
            card = { .back = panel(2), .name = text(3), .what = text(3), .key = text(3) };
        for (ecs::entity *one : { &game.title, &game.below, &game.more })
            *one = text(3);
        for (char const *name : { "step0", "step1", "step2", "step3", "step4", "bones0", "bones1", "bones2", "whoosh", "wall_down", "crate0", "crate1", "shine", "error", "click", "start", "blast0" })
            game.sounds.emplace(name, store->register_asset<assets::SoundAsset>(folder + name + ".wav"));
        build(reg);
    }
};

extern "C" std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<CryptGame>();
    game->name = "Crypt";
    game->plugins = { "physics" };
    return game;
}
