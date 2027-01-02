#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <queue>
#include <random>
#include <string>
#include <string_view>
#include <vector>

// The game without its pictures: where the walls are, who sees whom, who goes
// where. In meters; x to the right, y towards the camera. A knight takes the
// gold of a crypt and gets out. Light gives it away, cracked walls break (and
// are heard), a stone thrown is heard too, a skeleton that knows nothing falls in
// one blow. Eight crypts in a row (Run), larger and larger: the first one is
// always the same, the others are made from a number.
namespace crypt {

constexpr float kTile = 4.0f, kBody = 0.55f, kThick = 0.5f;
// Rooms and what is between: - and | walls, = and ! cracked ones.
// S start, G gold, L a torch on the wall at the back of the room, c coins,
// p what heals.
constexpr std::array<std::string_view, 11> kFirst{
    "+-+-+-+-+-+-+",
    "|c  |  L  |G|",
    "+ + + +-+ + +",
    "| |   | |   |",
    "+ +-+ + +-+ +",
    "|  L  |  L  |",
    "+-+ +-+ +-+=+",
    "|     ! |  c|",
    "+ +-+ + + + +",
    "|S    |   | |",
    "+-+-+-+-+-+-+",
};

struct Wall {
    glm::vec2 center;
    bool along_x;
    bool cracked;
    bool broken = false;
};

struct Input {
    glm::vec2 move{ 0.0f };
    bool sprint = false, strike = false, torch = false, toss = false; // the last three: just pressed
};

// What the knight has, from one crypt to the next.
struct Gear {
    int most = 3, health = 3, stones = 3; // stones: in each crypt
    bool soft = false, cloak = false, strong = false, swift = false;
};

// Guards walk their rounds. Runners are weak, but hear well and run as fast as
// the knight. Brutes take several blows, and give twice as hard ones.
enum class Kind { Guard, Runner, Brute };
struct Traits {
    int health, harm;
    float size, stroll, run, hears;
};
constexpr Traits traits(Kind kind)
{
    switch (kind) {
        case Kind::Runner: return { 1, 1, 0.85f, 2.0f, 4.4f, 1.6f };
        case Kind::Brute: return { 4, 2, 1.3f, 1.2f, 3.0f, 0.8f };
        case Kind::Guard: break;
    }
    return { 2, 1, 1.0f, 1.5f, 3.5f, 1.0f };
}

// On the floor: for who goes and gets them.
struct Loot {
    glm::vec2 at;
    bool heals = false, taken = false;
};
// In the air, then heard where it falls.
struct Stone {
    glm::vec2 from, to;
    float since = 0.0f;
    static constexpr float kFlies = 0.45f;
};
constexpr int kCoins = 10;

enum class Mind { Patrol, Look, Chase, Stunned, Down };
struct Skeleton {
    Kind kind = Kind::Guard;
    std::vector<glm::ivec2> rounds;
    glm::vec2 at{ 0.0f }, way{ 0.0f, 1.0f }, goal{ 0.0f };
    Mind mind = Mind::Patrol;
    std::size_t next = 0;
    float wait = 0.0f, notice = 0.0f, since = 0.0f, cooldown = 0.0f;
    int health = 2;
    float speed = 0.0f; // as it goes now, for its legs
};

struct Knight {
    glm::vec2 at{ 0.0f }, way{ 0.0f, -1.0f };
    float speed = 0.0f, strike = 9.0f, hurt = 9.0f; // the last two: seconds since
    int health = 3, stones = 3;
    bool torch = true, gold = false;
};

enum class What { Strike, Hit, Fall, Break, Seen, Hurt, Gold, Won, Lost, Torch, Toss, Stone, Coins, Heal };
struct Event {
    What what;
    glm::vec2 at;
};
enum class Phase { Playing, Won, Lost };

class World {
public:
    std::vector<Wall> walls;
    std::vector<glm::vec2> lamps; // in front of the wall they hang from
    std::vector<Skeleton> skeletons;
    std::vector<Event> events; // of the last step
    Knight knight;
    glm::vec2 start{ 0.0f }, gold{ 0.0f };
    Phase phase = Phase::Playing;
    float time = 0.0f;
    int down = 0, seen = 0, coins = 0; // seen: how many times
    int wide = 0, deep = 0; // in rooms
    int level = 1;
    std::vector<Loot> loot;
    std::vector<Stone> stones;
    Gear gear;

    // The first crypt, or the `level`th one made from `seed`.
    explicit World(int level_ = 1, std::uint32_t seed = 1, Gear const& gear_ = {})
        : level(level_), gear(gear_)
    {
        if (level <= 1) {
            read(std::vector<std::string>(kFirst.begin(), kFirst.end()));
            add(Kind::Guard, { { 1, 2 }, { 0, 0 } });
            add(Kind::Guard, { { 4, 0 }, { 2, 1 } });
            add(Kind::Guard, { { 3, 2 }, { 5, 1 } });
        } else {
            dig(seed * 7919u + static_cast<std::uint32_t>(level));
        }
        knight.health = gear.health;
        knight.stones = gear.stones;
    }
    // What is in its chest.
    int chest() const { return 50 + 25 * level; }

    static glm::vec2 middle(glm::ivec2 room) { return (glm::vec2(room) + 0.5f) * kTile; }
    glm::ivec2 room_of(glm::vec2 at) const { return glm::clamp(glm::ivec2(glm::floor(at / kTile)), glm::ivec2(0), glm::ivec2(wide - 1, deep - 1)); }
    bool has(glm::ivec2 room) const { return room.x >= 0 && room.y >= 0 && room.x < wide && room.y < deep; }
    // From a room to the one next to it: no wall, or one that is broken.
    bool open(glm::ivec2 room, glm::ivec2 step) const
    {
        int const wall = _wall_at[static_cast<std::size_t>((room.y * 2 + 1 + step.y) * (wide * 2 + 1) + room.x * 2 + 1 + step.x)];
        return has(room + step) && (wall < 0 || walls[static_cast<std::size_t>(wall)].broken);
    }
    // How many rooms away each one is from `from`, by the ways there are; -1: none.
    std::vector<int> steps_from(glm::ivec2 from) const
    {
        std::vector<int> away(static_cast<std::size_t>(wide * deep), -1);
        std::queue<glm::ivec2> next({ from });
        away[index(from)] = 0;
        for (; !next.empty(); next.pop())
            for (glm::ivec2 const step : kSteps)
                if (glm::ivec2 const room = next.front(); open(room, step) && away[index(room + step)] < 0) {
                    away[index(room + step)] = away[index(room)] + 1;
                    next.push(room + step);
                }
        return away;
    }
    std::size_t index(glm::ivec2 room) const { return static_cast<std::size_t>(room.y * wide + room.x); }

    // Nothing standing between the two. `wide`: for a body, not only for the eyes.
    bool clear(glm::vec2 a, glm::vec2 b, float wide = 0.0f) const
    {
        return std::ranges::none_of(walls, [&](Wall const& wall) {
            if (wall.broken)
                return false;
            glm::vec2 const half = half_of(wall) + wide, way = b - a;
            float from = 0.0f, to = 1.0f;
            for (int i = 0; i < 2; ++i) {
                float const low = wall.center[i] - half[i], high = wall.center[i] + half[i];
                if (std::abs(way[i]) < 1e-5f) {
                    if (a[i] < low || a[i] > high)
                        return false;
                    continue;
                }
                float const one = (low - a[i]) / way[i], other = (high - a[i]) / way[i];
                from = std::max(from, std::min(one, other));
                to = std::min(to, std::max(one, other));
            }
            return from < to;
        });
    }

    // In the light of a torch on a wall, or of its own.
    bool lit(glm::vec2 at) const
    {
        return std::ranges::any_of(lamps, [&](glm::vec2 lamp) { return glm::distance(lamp, at) < 4.6f && clear(lamp, at); });
    }
    bool knight_shows() const { return knight.torch || lit(knight.at); }
    bool sees(Skeleton const& one) const
    {
        glm::vec2 const to = knight.at - one.at;
        float const away = glm::length(to);
        if (away < 0.9f)
            return true;
        float const far = knight_shows() ? 9.5f : 2.4f;
        return away < (gear.cloak ? far * 0.72f : far) && glm::dot(to / away, one.way) > 0.35f && clear(one.at, knight.at);
    }

    // The next place to go to, on the way to `to` around the walls.
    glm::vec2 towards(glm::vec2 from, glm::vec2 to) const
    {
        glm::ivec2 const a = room_of(from), b = room_of(to);
        if (a == b || clear(from, to, kBody))
            return to;
        // From the end, so that each room knows the one after it.
        std::vector<int> before(static_cast<std::size_t>(wide * deep), -1);
        std::queue<glm::ivec2> next({ b });
        before[index(b)] = static_cast<int>(index(b));
        for (; !next.empty() && before[index(a)] < 0; next.pop())
            for (glm::ivec2 const step : kSteps)
                if (glm::ivec2 const room = next.front(); open(room, step) && before[index(room + step)] < 0) {
                    before[index(room + step)] = static_cast<int>(index(room));
                    next.push(room + step);
                }
        if (before[index(a)] < 0)
            return from;
        int const after = before[index(a)];
        glm::vec2 const door = middle({ after % wide, after / wide });
        // Straight to the next room once its door is in front.
        return clear(from, door, kBody) ? door : middle(a);
    }

    // The cracked wall in front of the knight, if any.
    Wall *breakable()
    {
        for (Wall& wall : walls) {
            glm::vec2 const to = wall.center - knight.at;
            if (wall.cracked && !wall.broken && glm::length(to) < 2.7f && glm::dot(glm::normalize(to), knight.way) > 0.3f)
                return &wall;
        }
        return nullptr;
    }

    void step(Input const& input, float dt)
    {
        events.clear();
        if (phase != Phase::Playing || dt <= 0.0f)
            return;
        time += dt;
        move_knight(input, dt);
        for (Skeleton& one : skeletons)
            think(one, dt);
        for (Stone& stone : stones)
            if ((stone.since += dt) >= Stone::kFlies) {
                events.push_back({ What::Stone, stone.to });
                noise(stone.to, 7.5f);
            }
        std::erase_if(stones, [](Stone const& stone) { return stone.since >= Stone::kFlies; });
        if (phase != Phase::Playing)
            return;
        for (Loot& one : loot) {
            if (one.taken || glm::distance(knight.at, one.at) > 1.0f || (one.heals && knight.health >= gear.most))
                continue;
            one.taken = true;
            if (one.heals)
                ++knight.health;
            else
                coins += kCoins;
            events.push_back({ one.heals ? What::Heal : What::Coins, one.at });
        }
        if (!knight.gold && glm::distance(knight.at, gold) < 1.5f) {
            knight.gold = true;
            coins += chest();
            events.push_back({ What::Gold, gold });
            noise(gold, 100.0f);
        }
        if (knight.gold && glm::distance(knight.at, start) < 1.5f) {
            phase = Phase::Won;
            events.push_back({ What::Won, start });
        }
    }

private:
    static constexpr std::array<glm::ivec2, 4> kSteps{ glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) };
    std::vector<int> _wall_at; // of the plan's characters: which wall, or -1

    void read(std::vector<std::string> const& plan)
    {
        wide = static_cast<int>(plan[0].size()) / 2;
        deep = static_cast<int>(plan.size()) / 2;
        _wall_at.assign(plan.size() * plan[0].size(), -1);
        for (std::size_t y = 0; y < plan.size(); ++y)
            for (std::size_t x = 0; x < plan[0].size(); ++x) {
                char const c = plan[y][x];
                glm::vec2 const at = glm::vec2(static_cast<float>(x), static_cast<float>(y)) * kTile * 0.5f;
                if (c == '-' || c == '=' || c == '|' || c == '!') {
                    _wall_at[y * plan[0].size() + x] = static_cast<int>(walls.size());
                    walls.push_back({ at, c == '-' || c == '=', c == '=' || c == '!' });
                } else if (c == 'S') {
                    start = at;
                } else if (c == 'G') {
                    gold = at;
                } else if (c == 'c' || c == 'p') {
                    loot.push_back({ at + glm::vec2(0.9f, 0.5f), c == 'p' });
                }
                if (c == 'L' || c == 'G')
                    lamps.push_back(at + glm::vec2(0.0f, -kTile * 0.5f + 1.4f));
            }
        knight.at = start;
    }

    void add(Kind kind, std::vector<glm::ivec2> rounds)
    {
        Skeleton one;
        one.kind = kind;
        one.health = traits(kind).health;
        one.at = middle(rounds.front());
        one.rounds = std::move(rounds);
        skeletons.push_back(std::move(one));
    }

    // Another crypt: a way from any room to any other, a few more, and cracked
    // walls where they spare the longest detours. The gold is far.
    void dig(std::uint32_t seed)
    {
        std::minstd_rand dice(seed % 2147483646u + 1u);
        dice.discard(8);
        // The same on every machine, as the distributions of the library aren't.
        auto const roll = [&](int most) { return static_cast<int>(dice() / 7u % static_cast<std::uint32_t>(most)); };
        int const w = 6 + level / 3, d = 5 + level / 4;
        std::vector<std::string> plan(static_cast<std::size_t>(d * 2 + 1), std::string(static_cast<std::size_t>(w * 2 + 1), ' '));
        auto const cell = [&](glm::ivec2 room, glm::ivec2 step = { 0, 0 }) -> char& {
            return plan[static_cast<std::size_t>(room.y * 2 + 1 + step.y)][static_cast<std::size_t>(room.x * 2 + 1 + step.x)];
        };
        for (std::size_t y = 0; y < plan.size(); ++y)
            for (std::size_t x = 0; x < plan[0].size(); ++x)
                plan[y][x] = y % 2 == 0 && x % 2 == 0 ? '+' : y % 2 == 0 ? '-' : x % 2 == 0 ? '|' : ' ';
        glm::ivec2 const first(roll(w), d - 1);
        std::vector<glm::ivec2> way{ first };
        std::vector<bool> been(static_cast<std::size_t>(w * d), false);
        auto const at = [&](glm::ivec2 room) { return static_cast<std::size_t>(room.y * w + room.x); };
        auto const in = [&](glm::ivec2 room) { return room.x >= 0 && room.y >= 0 && room.x < w && room.y < d; };
        been[at(first)] = true;
        while (!way.empty()) {
            glm::ivec2 const room = way.back();
            std::vector<glm::ivec2> ways;
            for (glm::ivec2 const step : kSteps)
                if (in(room + step) && !been[at(room + step)])
                    ways.push_back(step);
            if (ways.empty()) {
                way.pop_back();
                continue;
            }
            glm::ivec2 const step = ways[static_cast<std::size_t>(roll(static_cast<int>(ways.size())))];
            cell(room, step) = ' ';
            been[at(room + step)] = true;
            way.push_back(room + step);
        }
        for (int y = 0; y < d; ++y)
            for (int x = 0; x < w; ++x)
                for (glm::ivec2 const step : { glm::ivec2(1, 0), glm::ivec2(0, 1) })
                    if (in(glm::ivec2(x, y) + step) && roll(100) < 17)
                        cell({ x, y }, step) = ' ';
        // As it is so far, to know how far things are.
        cell(first) = 'S';
        World drawn(plan);
        std::vector<int> const away = drawn.steps_from(first);
        // The chest is under a torch: with a wall at its back.
        glm::ivec2 last = first;
        for (int y = 0; y < d; ++y)
            for (int x = 0; x < w; ++x)
                if (cell({ x, y }, { 0, -1 }) == '-' && away[at({ x, y })] > away[at(last)])
                    last = { x, y };
        cell(last) = 'G';
        std::vector<std::pair<int, std::pair<glm::ivec2, glm::ivec2>>> spared;
        for (int y = 0; y < d; ++y)
            for (int x = 0; x < w; ++x) {
                std::vector<int> const from = drawn.steps_from({ x, y });
                for (glm::ivec2 const step : { glm::ivec2(1, 0), glm::ivec2(0, 1) })
                    if (glm::ivec2 const other = glm::ivec2(x, y) + step; in(other) && cell({ x, y }, step) != ' ' && other != last)
                        spared.push_back({ from[at(other)], { { x, y }, step } });
            }
        std::ranges::stable_sort(spared, std::greater<>{}, [](auto const& one) { return one.first; });
        for (std::size_t i = 0; i < std::min<std::size_t>(spared.size(), static_cast<std::size_t>(2 + level / 2)); ++i)
            if (auto const& [room, step] = spared[i].second; spared[i].first >= 4)
                cell(room, step) = step.y != 0 ? '=' : '!';
        // In the rooms left: torches, coins where the ways end, what heals.
        std::vector<glm::ivec2> rooms;
        for (int y = 0; y < d; ++y)
            for (int x = 0; x < w; ++x)
                if (cell({ x, y }) == ' ')
                    rooms.push_back({ x, y });
        for (std::size_t i = rooms.size(); i > 1; --i)
            std::swap(rooms[i - 1], rooms[static_cast<std::size_t>(roll(static_cast<int>(i)))]);
        int torches = 3 + level / 2, coins_left = 3 + level / 2, heals = level >= 5 ? 2 : 1;
        auto const doors = [&](glm::ivec2 room) { return std::ranges::count_if(kSteps, [&](glm::ivec2 step) { return cell(room, step) == ' '; }); };
        for (bool const ends : { true, false })
            for (glm::ivec2 const room : rooms) {
                if (cell(room) != ' ' || away[at(room)] < 2 || (ends && doors(room) > 1))
                    continue;
                if (coins_left > 0 && (ends || roll(3) == 0))
                    cell(room) = --coins_left >= 0 ? 'c' : ' ';
                else if (heals > 0)
                    cell(room) = --heals >= 0 ? 'p' : ' ';
                else if (!ends && torches > 0 && cell(room, { 0, -1 }) == '-')
                    cell(room) = --torches >= 0 ? 'L' : ' ';
            }
        read(plan);
        // Nobody close to the start.
        std::vector<glm::ivec2> posts;
        for (glm::ivec2 const room : rooms)
            if (away[at(room)] >= 3)
                posts.push_back(room);
        int const many = std::min(2 + level, static_cast<int>(posts.size()));
        for (int i = 0; i < many; ++i) {
            glm::ivec2 const post = posts[static_cast<std::size_t>(i)];
            std::vector<int> const from = steps_from(post);
            std::vector<glm::ivec2> ends;
            for (glm::ivec2 const room : rooms)
                if (from[at(room)] >= 2 && from[at(room)] <= 4 && away[at(room)] >= 2)
                    ends.push_back(room);
            glm::ivec2 const end = ends.empty() ? post : ends[static_cast<std::size_t>(roll(static_cast<int>(ends.size())))];
            int const luck = roll(100);
            add(level >= 4 && (i == 0 || luck < 12) ? Kind::Brute : luck < 20 + level * 4 ? Kind::Runner : Kind::Guard, { post, end });
        }
    }
    explicit World(std::vector<std::string> const& plan) { read(plan); }

    static glm::vec2 half_of(Wall const& wall)
    {
        float const along = kTile * 0.5f + kThick;
        return wall.along_x ? glm::vec2(along, kThick) : glm::vec2(kThick, along);
    }

    void keep_out(glm::vec2& at) const
    {
        for (int again = 0; again < 3; ++again)
            for (Wall const& wall : walls) {
                if (wall.broken)
                    continue;
                glm::vec2 const half = half_of(wall), nearest = glm::clamp(at, wall.center - half, wall.center + half), out = at - nearest;
                float const away = glm::length(out);
                if (away > 1e-4f && away < kBody)
                    at = nearest + out / away * kBody;
            }
    }

    static void turn(glm::vec2& way, glm::vec2 to, float most)
    {
        float const from = std::atan2(way.y, way.x);
        float const by = std::remainder(std::atan2(to.y, to.x) - from, glm::two_pi<float>());
        float const angle = from + std::clamp(by, -most, most);
        way = { std::cos(angle), std::sin(angle) };
    }

    // Who isn't after the knight already goes and looks.
    void noise(glm::vec2 at, float reach)
    {
        for (Skeleton& one : skeletons)
            if ((one.mind == Mind::Patrol || one.mind == Mind::Look) && glm::distance(one.at, at) < reach * traits(one.kind).hears) {
                one.mind = Mind::Look;
                one.goal = at;
                one.since = 0.0f;
            }
    }

    void move_knight(Input const& input, float dt)
    {
        knight.strike += dt;
        knight.hurt += dt;
        if (input.torch) {
            knight.torch = !knight.torch;
            events.push_back({ What::Torch, knight.at });
        }
        float const wanted = glm::length(input.move);
        knight.speed = wanted < 0.1f || knight.strike < 0.35f ? 0.0f : (input.sprint ? 4.6f : 2.7f) * (gear.swift ? 1.15f : 1.0f);
        if (knight.speed > 0.0f) {
            glm::vec2 const way = input.move / wanted;
            turn(knight.way, way, 12.0f * dt);
            knight.at += way * knight.speed * dt;
            keep_out(knight.at);
            if (input.sprint)
                noise(knight.at, gear.soft ? 2.2f : 5.0f);
        }
        if (input.toss && knight.stones > 0) {
            --knight.stones;
            // Short of the wall in front.
            float far = 8.0f;
            while (far > 0.5f && !clear(knight.at, knight.at + knight.way * far, 0.15f))
                far -= 0.25f;
            stones.push_back({ knight.at, knight.at + knight.way * far });
            events.push_back({ What::Toss, knight.at });
        }
        if (!input.strike || knight.strike < 0.6f)
            return;
        knight.strike = 0.0f;
        events.push_back({ What::Strike, knight.at });
        for (Skeleton& one : skeletons) {
            glm::vec2 const to = one.at - knight.at;
            float const away = glm::length(to);
            if (one.mind == Mind::Down || away > 2.1f || (away > 1.0f && glm::dot(to / away, knight.way) < 0.3f) || !clear(knight.at, one.at))
                continue;
            one.health -= (one.mind == Mind::Chase || one.mind == Mind::Stunned ? 1 : 2) + (gear.strong ? 1 : 0);
            one.since = 0.0f;
            if (one.health <= 0) {
                one.mind = Mind::Down;
                ++down;
                events.push_back({ What::Fall, one.at });
            } else {
                one.mind = Mind::Stunned;
                one.at += to / std::max(away, 0.1f) * (one.kind == Kind::Brute ? 0.3f : 0.8f);
                keep_out(one.at);
                events.push_back({ What::Hit, one.at });
            }
            return;
        }
        if (Wall *wall = breakable()) {
            wall->broken = true;
            events.push_back({ What::Break, wall->center });
            noise(wall->center, 9.0f);
        }
    }

    void walk(Skeleton& one, glm::vec2 to, float speed, float dt)
    {
        glm::vec2 const next = towards(one.at, to), way = next - one.at;
        float const away = glm::length(way);
        one.speed = away > 0.05f ? speed : 0.0f;
        if (one.speed <= 0.0f)
            return;
        turn(one.way, way / away, 7.0f * dt);
        one.at += way / away * std::min(speed * dt, away);
        keep_out(one.at);
    }

    void think(Skeleton& one, float dt)
    {
        one.since += dt;
        one.cooldown -= dt;
        one.speed = 0.0f;
        if (one.mind == Mind::Down)
            return;
        if (one.mind == Mind::Stunned) {
            if (one.since > (one.kind == Kind::Brute ? 0.7f : 1.4f))
                chase(one);
            return;
        }
        bool const seen = sees(one);
        if (one.mind == Mind::Chase) {
            if (seen) {
                one.goal = knight.at;
                one.since = 0.0f;
            }
            walk(one, one.goal, traits(one.kind).run, dt);
            if (one.since > 2.5f) {
                one.mind = Mind::Look;
                one.since = 0.0f;
                one.notice = 0.0f;
            }
            if (glm::distance(one.at, knight.at) < 1.25f && one.cooldown <= 0.0f && clear(one.at, knight.at))
                hurt(one);
            return;
        }
        // Half a second to make out what it is, more from far.
        one.notice = std::clamp(one.notice + (seen ? dt / (0.35f + 0.05f * glm::distance(one.at, knight.at)) : -dt * 0.7f), 0.0f, 1.0f);
        if (one.notice >= 1.0f) {
            chase(one);
            ++this->seen;
            events.push_back({ What::Seen, one.at });
            return;
        }
        if (seen) {
            turn(one.way, glm::normalize(knight.at - one.at + glm::vec2(1e-4f)), 3.0f * dt);
            return;
        }
        if (one.mind == Mind::Look) {
            if (glm::distance(one.at, one.goal) > 1.6f && one.since < 12.0f) {
                walk(one, one.goal, 2.2f, dt);
                one.wait = 2.0f;
            } else if ((one.wait -= dt) > 0.0f) {
                turn(one.way, { -one.way.y, one.way.x }, 2.0f * dt);
            } else {
                one.mind = Mind::Patrol;
            }
            return;
        }
        glm::vec2 const goal = middle(one.rounds[one.next]);
        if (glm::distance(one.at, goal) > 0.2f) {
            walk(one, goal, traits(one.kind).stroll, dt);
            one.wait = 1.6f;
        } else if ((one.wait -= dt) <= 0.0f) {
            one.next = (one.next + 1) % one.rounds.size();
        }
    }

    void chase(Skeleton& one)
    {
        one.mind = Mind::Chase;
        one.goal = knight.at;
        one.since = 0.0f;
        one.cooldown = std::max(one.cooldown, 0.4f);
    }

    void hurt(Skeleton& one)
    {
        one.cooldown = 1.3f;
        if (knight.hurt < 0.8f)
            return;
        knight.hurt = 0.0f;
        knight.health -= traits(one.kind).harm;
        knight.at += glm::normalize(knight.at - one.at + glm::vec2(1e-4f)) * 0.7f;
        keep_out(knight.at);
        events.push_back({ What::Hurt, knight.at });
        if (knight.health <= 0) {
            phase = Phase::Lost;
            events.push_back({ What::Lost, knight.at });
        }
    }
};

// What is offered between two crypts.
enum class Boon { Heart, Stones, Soft, Cloak, Strong, Swift };
struct BoonText {
    char const *name, *what;
};
constexpr std::array<BoonText, 6> kBoons{ {
    { "Heart", "one more health, and all of it back" },
    { "Pebbles", "three more stones in each crypt" },
    { "Soft boots", "running is hardly heard" },
    { "Dark cloak", "seen from less far" },
    { "Strong arm", "each blow counts for one more" },
    { "Swift feet", "faster, on foot as running" },
} };

// A game: the crypts one after the other.
struct Run {
    static constexpr int kLast = 8;
    std::uint32_t seed = 1;
    int level = 1, gold = 0;
    Gear gear;

    World crypt() const { return World(level, seed, gear); }

    // Three to choose from, none it has already.
    std::array<Boon, 3> offer() const
    {
        std::vector<Boon> left{ Boon::Heart, Boon::Stones };
        if (!gear.soft)
            left.push_back(Boon::Soft);
        if (!gear.cloak)
            left.push_back(Boon::Cloak);
        if (!gear.strong)
            left.push_back(Boon::Strong);
        if (!gear.swift)
            left.push_back(Boon::Swift);
        std::minstd_rand dice(seed + static_cast<std::uint32_t>(level) * 101u);
        dice.discard(4);
        for (std::size_t i = left.size(); i > 1; --i)
            std::swap(left[i - 1], left[dice() / 7u % i]);
        // Only two left: one of them twice.
        return { left[0], left[1], left[2 % left.size()] };
    }

    // Out of `world` with its gold: not seen once is worth more.
    static constexpr int kUnseen = 50;
    static int worth(World const& world) { return world.coins + (world.seen == 0 ? kUnseen : 0); }
    void leave(World const& world)
    {
        gold += worth(world);
        gear.health = std::min(world.knight.health + 1, gear.most);
    }
    void take(Boon boon)
    {
        switch (boon) {
            case Boon::Heart: gear.health = ++gear.most; break;
            case Boon::Stones: gear.stones += 3; break;
            case Boon::Soft: gear.soft = true; break;
            case Boon::Cloak: gear.cloak = true; break;
            case Boon::Strong: gear.strong = true; break;
            case Boon::Swift: gear.swift = true; break;
        }
        ++level;
    }
};

// Plays by itself: to check that the game can be won, and to film it. Through
// the cracked wall of the first crypt with its torch out, the gold, and back the
// same way.
struct Pilot {
    float pause = 0.0f;

    Input play(World& world, float dt)
    {
        Input input;
        Knight const& knight = world.knight;
        pause -= dt;
        // Dark but for the first steps, for one to see where it is.
        if (knight.torch == (world.time > 3.0f))
            input.torch = true;
        for (Skeleton const& one : world.skeletons) {
            glm::vec2 const to = one.at - knight.at;
            float const away = glm::length(to);
            if (one.mind == Mind::Down || !world.clear(knight.at, one.at))
                continue;
            if (away < 1.9f || (one.mind == Mind::Chase && away < 4.0f)) {
                input.move = away > 1.5f && one.mind != Mind::Chase ? to : to * 0.2f / away;
                input.strike = away < 1.9f;
                return input;
            }
            // It comes this way: still, in the dark, until it is close or gone.
            if (!world.knight_shows() && away < 5.0f && glm::dot(one.way, -to / away) > 0.5f && pause > -6.0f) {
                if (pause < -5.0f)
                    pause = 4.0f;
                return input;
            }
        }
        glm::vec2 const goal = knight.gold ? world.start : world.gold;
        glm::vec2 const door = World::middle({ 2, 3 });
        auto const cracked = std::ranges::find_if(world.walls, [](Wall const& wall) { return wall.cracked && !wall.along_x; });
        if (world.level == 1 && !cracked->broken) {
            if (glm::distance(knight.at, door) > 0.4f) {
                input.move = world.towards(knight.at, door) - knight.at;
            } else {
                input.move = glm::vec2(1.0f, 0.0f);
                input.strike = knight.way.x > 0.95f;
            }
            return input;
        }
        input.move = world.towards(knight.at, goal) - knight.at;
        input.sprint = knight.gold;
        return input;
    }
};

}
