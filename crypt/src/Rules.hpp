#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <queue>
#include <string_view>
#include <vector>

// The game without its pictures: where the walls are, who sees whom, who goes
// where. In meters; x to the right, y towards the camera. A knight takes the
// gold of a crypt and gets out. Light gives it away, cracked walls break (and
// are heard), a skeleton that knows nothing falls in one blow.
namespace crypt {

constexpr float kTile = 4.0f, kBody = 0.55f, kThick = 0.5f;
constexpr int kWide = 6, kDeep = 5;
// Rooms and what is between: - and | walls, = and ! cracked ones.
// S start, G gold, L a torch on the wall at the back of the room.
constexpr std::array<std::string_view, kDeep * 2 + 1> kPlan{
    "+-+-+-+-+-+-+",
    "|   |  L  |G|",
    "+ + + +-+ + +",
    "| |   | |   |",
    "+ +-+ + +-+ +",
    "|  L  |  L  |",
    "+-+ +-+ +-+=+",
    "|     ! |   |",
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
    bool sprint = false, strike = false, torch = false; // the last two: just pressed
};

enum class Mind { Patrol, Look, Chase, Stunned, Down };
struct Skeleton {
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
    int health = 3;
    bool torch = true, gold = false;
};

enum class What { Strike, Hit, Fall, Break, Seen, Hurt, Gold, Won, Lost, Torch, Step };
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
    int down = 0;

    World() { reset(); }

    static glm::vec2 middle(glm::ivec2 room) { return (glm::vec2(room) + 0.5f) * kTile; }
    static glm::ivec2 room_of(glm::vec2 at) { return glm::clamp(glm::ivec2(glm::floor(at / kTile)), glm::ivec2(0), glm::ivec2(kWide - 1, kDeep - 1)); }

    void reset()
    {
        *this = World(0);
        for (int y = 0; y < static_cast<int>(kPlan.size()); ++y)
            for (int x = 0; x < static_cast<int>(kPlan[0].size()); ++x) {
                char const c = kPlan[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
                glm::vec2 const at = glm::vec2(static_cast<float>(x), static_cast<float>(y)) * kTile * 0.5f;
                if (c == '-' || c == '=')
                    walls.push_back({ at, true, c == '=' });
                else if (c == '|' || c == '!')
                    walls.push_back({ at, false, c == '!' });
                else if (c == 'S')
                    start = at;
                else if (c == 'G')
                    gold = at;
                if (c == 'L' || c == 'G')
                    lamps.push_back(at + glm::vec2(0.0f, -kTile * 0.5f + 1.4f));
            }
        knight.at = start;
        auto const add = [&](std::vector<glm::ivec2> rounds) {
            Skeleton one;
            one.at = middle(rounds.front());
            one.rounds = std::move(rounds);
            skeletons.push_back(std::move(one));
        };
        add({ { 1, 2 }, { 0, 0 } });
        add({ { 4, 0 }, { 2, 1 } });
        add({ { 3, 2 }, { 5, 1 } });
    }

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
        return away < (knight_shows() ? 9.5f : 2.4f) && glm::dot(to / away, one.way) > 0.35f && clear(one.at, knight.at);
    }

    // The next place to go to, on the way to `to` around the walls.
    glm::vec2 towards(glm::vec2 from, glm::vec2 to) const
    {
        glm::ivec2 const a = room_of(from), b = room_of(to);
        if (a == b || clear(from, to, kBody))
            return to;
        std::array<int, static_cast<std::size_t>(kWide * kDeep)> before;
        before.fill(-1);
        auto const index = [](glm::ivec2 room) { return static_cast<std::size_t>(room.y * kWide + room.x); };
        // From the end, so that each room knows the one after it.
        std::queue<glm::ivec2> next({ b });
        before[index(b)] = static_cast<int>(index(b));
        while (!next.empty() && before[index(a)] < 0) {
            glm::ivec2 const room = next.front();
            next.pop();
            for (glm::ivec2 const step : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                glm::ivec2 const other = room + step;
                if (other.x < 0 || other.y < 0 || other.x >= kWide || other.y >= kDeep || before[index(other)] >= 0 || !clear(middle(room), middle(other)))
                    continue;
                before[index(other)] = static_cast<int>(index(room));
                next.push(other);
            }
        }
        if (before[index(a)] < 0)
            return from;
        int const after = before[index(a)];
        glm::vec2 const door = middle({ after % kWide, after / kWide });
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
        if (phase != Phase::Playing)
            return;
        if (!knight.gold && glm::distance(knight.at, gold) < 1.5f) {
            knight.gold = true;
            events.push_back({ What::Gold, gold });
            noise(gold, 100.0f);
        }
        if (knight.gold && glm::distance(knight.at, start) < 1.5f) {
            phase = Phase::Won;
            events.push_back({ What::Won, start });
        }
    }

private:
    explicit World(int) {}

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
            if ((one.mind == Mind::Patrol || one.mind == Mind::Look) && glm::distance(one.at, at) < reach) {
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
        knight.speed = wanted < 0.1f || knight.strike < 0.35f ? 0.0f : (input.sprint ? 4.6f : 2.7f);
        if (knight.speed > 0.0f) {
            glm::vec2 const way = input.move / wanted;
            turn(knight.way, way, 12.0f * dt);
            knight.at += way * knight.speed * dt;
            keep_out(knight.at);
            if (input.sprint)
                noise(knight.at, 5.0f);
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
            one.health -= one.mind == Mind::Chase || one.mind == Mind::Stunned ? 1 : 2;
            one.since = 0.0f;
            if (one.health <= 0) {
                one.mind = Mind::Down;
                ++down;
                events.push_back({ What::Fall, one.at });
            } else {
                one.mind = Mind::Stunned;
                one.at += to / std::max(away, 0.1f) * 0.8f;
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
            if (one.since > 1.4f)
                chase(one);
            return;
        }
        bool const seen = sees(one);
        if (one.mind == Mind::Chase) {
            if (seen) {
                one.goal = knight.at;
                one.since = 0.0f;
            }
            walk(one, one.goal, 3.5f, dt);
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
            walk(one, goal, 1.5f, dt);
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
        --knight.health;
        knight.at += glm::normalize(knight.at - one.at + glm::vec2(1e-4f)) * 0.7f;
        keep_out(knight.at);
        events.push_back({ What::Hurt, knight.at });
        if (knight.health <= 0) {
            phase = Phase::Lost;
            events.push_back({ What::Lost, knight.at });
        }
    }
};

// Plays by itself: to check that the game can be won, and to film it. Through
// the cracked wall with its torch out, the gold, and back the same way.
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
        Wall const& cracked = *std::ranges::find_if(world.walls, [](Wall const& wall) { return wall.cracked && !wall.along_x; });
        if (!cracked.broken) {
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
