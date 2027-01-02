#include "../src/Rules.hpp"
#include <algorithm>
#include <cstdio>

// The rules without a window. Usage: crypt_tests [-h|--help]
static int failed = 0;
#define CHECK(what, said) do { if (!(what)) { std::printf("FAILED %s: %s\n", said, #what); ++failed; } } while (false)

int main(int argc, char **argv)
{
    if (argc > 1) {
        std::printf("Usage: %s\nThe tests of the rules of crypt: no option, no environment variable.\nExample: %s\n", argv[0], argv[0]);
        return 0;
    }
    using namespace crypt;
    constexpr float dt = 1.0f / 60.0f;
    {
        World world;
        CHECK(world.walls.size() > 30 && world.lamps.size() == 4 && world.skeletons.size() == 3, "the plan is read");
        // On foot, without breaking anything, the gold can be reached.
        glm::vec2 at = world.start;
        for (int i = 0; i < 4000 && glm::distance(at, world.gold) > 0.3f; ++i) {
            glm::vec2 const way = world.towards(at, world.gold) - at;
            at += way / std::max(glm::length(way), 0.05f) * 0.05f;
        }
        CHECK(glm::distance(at, world.gold) < 0.4f, "a way without breaking a wall");
        for (Skeleton const& one : world.skeletons)
            CHECK(world.room_of(one.at) != world.room_of(world.start), "nobody at the start");
    }
    {
        // Seen from as far as the light goes, not in the dark, never through a wall.
        World world;
        Skeleton one;
        one.at = World::middle({ 0, 4 });
        one.way = { 1.0f, 0.0f };
        world.knight.at = World::middle({ 1, 4 });
        CHECK(world.sees(one), "a torch shows");
        world.knight.torch = false;
        CHECK(!world.sees(one), "hidden in the dark");
        one.way = { -1.0f, 0.0f };
        world.knight.torch = true;
        CHECK(!world.sees(one), "no eyes in its back");
        one.at = World::middle({ 1, 3 });
        one.way = { 0.0f, 1.0f };
        CHECK(!world.sees(one), "not through a wall");
    }
    {
        // From behind, one blow; a cracked wall opens, and is heard.
        World world;
        world.skeletons[0].at = world.knight.at + glm::vec2(0.0f, -1.6f);
        world.skeletons[0].way = { 0.0f, -1.0f };
        world.step({ .strike = true }, dt);
        CHECK(world.skeletons[0].mind == Mind::Down, "one blow from behind");
        world.knight.at = World::middle({ 2, 3 });
        world.knight.way = { 1.0f, 0.0f };
        CHECK(!world.clear(World::middle({ 2, 3 }), World::middle({ 3, 3 })), "a wall");
        world.knight.strike = 9.0f;
        world.step({ .strike = true }, dt);
        CHECK(world.clear(World::middle({ 2, 3 }), World::middle({ 3, 3 })), "no wall any more");
        CHECK(world.skeletons[2].mind == Mind::Look, "heard");
    }
    {
        // Standing in the light, one is found, and loses.
        World world;
        world.knight.at = world.lamps[1] + glm::vec2(0.0f, 0.8f);
        for (int i = 0; i < 60 * 60 && world.phase == Phase::Playing; ++i)
            world.step({}, dt);
        CHECK(world.phase == Phase::Lost, "caught when doing nothing in the light");
    }
    {
        World world;
        Pilot pilot;
        glm::vec2 most(0.0f);
        for (int i = 0; i < 60 * 120 && world.phase == Phase::Playing; ++i) {
            world.step(pilot.play(world, dt), dt);
            most = glm::max(most, glm::abs(world.knight.at - glm::vec2(world.wide, world.deep) * kTile * 0.5f));
        }
        std::printf("the pilot: %s in %.1f s, %d down, %d health left\n", world.phase == Phase::Won ? "won" : world.phase == Phase::Lost ? "lost" : "still there", static_cast<double>(world.time), world.down, world.knight.health);
        CHECK(world.phase == Phase::Won, "it can be won");
        CHECK(most.x < 12.0f && most.y < 10.0f, "never out of the walls");
    }
    {
        // A stone is heard where it falls; coins are taken, what heals only when hurt.
        World world;
        world.knight.way = { 0.0f, -1.0f };
        world.step({ .toss = true }, dt);
        CHECK(world.stones.size() == 1 && world.knight.stones == 2 && world.clear(world.knight.at, world.stones[0].to), "in the air, and not through a wall");
        world.skeletons[0].at = World::middle({ 0, 2 });
        for (int i = 0; i < 30; ++i)
            world.step({}, dt);
        CHECK(world.stones.empty() && world.skeletons[0].mind == Mind::Look, "one goes and looks");
        CHECK(world.loot.size() == 2, "coins in the first crypt");
        world.loot = { { world.knight.at }, { world.knight.at, true } };
        world.step({}, dt);
        CHECK(world.coins == kCoins && world.loot[0].taken && !world.loot[1].taken, "coins, and nothing to heal");
        world.knight.health = 1;
        world.step({}, dt);
        CHECK(world.knight.health == 2 && world.loot[1].taken, "healed");
    }
    {
        // The three kinds, and what one is given.
        World world;
        auto const blows = [&](Kind kind, bool strong) {
            world.gear.strong = strong;
            Skeleton one;
            one.kind = kind;
            one.health = traits(kind).health;
            world.skeletons = { one };
            int many = 0;
            for (; many < 9 && world.skeletons[0].mind != Mind::Down; ++many) {
                world.skeletons[0].at = world.knight.at + world.knight.way * 1.5f;
                world.skeletons[0].cooldown = 9.0f;
                world.knight.strike = 9.0f;
                world.step({ .strike = true }, dt);
            }
            return many;
        };
        CHECK(blows(Kind::Guard, false) == 1 && blows(Kind::Runner, false) == 1 && blows(Kind::Brute, false) == 3 && blows(Kind::Brute, true) == 2, "blows from behind");
        Run run;
        World out = run.crypt();
        out.coins = 75;
        out.knight.health = 1;
        run.leave(out);
        CHECK(run.gold == 75 + Run::kUnseen && run.gear.health == 2, "its gold, and one health back");
        run.take(Boon::Heart);
        CHECK(run.level == 2 && run.gear.most == 4 && run.gear.health == 4, "a heart");
        for (Boon const boon : { Boon::Soft, Boon::Cloak, Boon::Strong, Boon::Swift })
            run.take(boon);
        for (Boon const boon : run.offer())
            CHECK(boon == Boon::Heart || boon == Boon::Stones, "nothing it has already");
    }
    // Every crypt can be done without breaking a wall, and starts in peace.
    for (int level = 2; level <= Run::kLast; ++level) {
        int won = 0, lost = 0, kinds[3] = {};
        float longest = 0.0f;
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            World world(level, seed), same(level, seed);
            CHECK(world.walls.size() == same.walls.size() && world.gold == same.gold && world.skeletons.size() == same.skeletons.size(), "the same number, the same crypt");
            auto const away = world.steps_from(world.room_of(world.start));
            CHECK(std::ranges::none_of(away, [](int one) { return one < 0; }), "every room has a way to it");
            CHECK(away[world.index(world.room_of(world.gold))] >= 6, "the gold is far");
            CHECK(std::ranges::any_of(world.walls, [](Wall const& wall) { return wall.cracked; }), "a wall to break");
            CHECK(static_cast<int>(world.skeletons.size()) == 2 + level && static_cast<int>(world.loot.size()) >= 3, "somebody, and something to take");
            for (glm::vec2 const lamp : world.lamps)
                CHECK(!world.clear(lamp, lamp - glm::vec2(0.0f, 1.8f)), "a torch on a wall");
            for (Skeleton const& one : world.skeletons) {
                CHECK(away[world.index(world.room_of(one.at))] >= 3, "nobody close to the start");
                ++kinds[static_cast<int>(one.kind)];
            }
            Pilot pilot;
            for (int i = 0; i < 60 * 240 && world.phase == Phase::Playing; ++i)
                world.step(pilot.play(world, dt), dt);
            won += world.phase == Phase::Won;
            lost += world.phase == Phase::Lost;
            longest = std::max(longest, world.phase == Phase::Won ? world.time : 0.0f);
        }
        std::printf("crypt %d: the pilot won %d and lost %d of 40, %.0f s at most; %d guards, %d runners, %d brutes\n", level, won, lost, static_cast<double>(longest), kinds[0], kinds[1], kinds[2]);
        CHECK(won >= 3, "it can be won, even by the pilot");
    }
    std::printf(failed ? "%d failed\n" : "all passed\n", failed);
    return failed != 0;
}
