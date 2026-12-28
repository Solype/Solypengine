#include "../src/Rules.hpp"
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
            CHECK(World::room_of(one.at) != World::room_of(world.start), "nobody at the start");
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
            most = glm::max(most, glm::abs(world.knight.at - glm::vec2(kWide, kDeep) * kTile * 0.5f));
        }
        std::printf("the pilot: %s in %.1f s, %d down, %d health left\n", world.phase == Phase::Won ? "won" : world.phase == Phase::Lost ? "lost" : "still there", static_cast<double>(world.time), world.down, world.knight.health);
        CHECK(world.phase == Phase::Won, "it can be won");
        CHECK(most.x < kWide * kTile * 0.5f && most.y < kDeep * kTile * 0.5f, "never out of the walls");
    }
    std::printf(failed ? "%d failed\n" : "all passed\n", failed);
    return failed != 0;
}
