// A tiny game whose systems are libraries of their own, for
// split_systems_tests. One library per PART and VERSION:
//   PART 0: the game;
//   PART 1: CountSystem. 1, then 2 counting by ten, 3 built from other
//           headers, 4 calling what the game doesn't have, 5 waiting for
//           ReportSystem, which waits for it;
//   PART 2: ReportSystem, after CountSystem.
#if PART == 1
    #define SOLYPENGINE_SYSTEMS_ELSEWHERE ";ReportSystem;"
#elif PART == 2
    #define SOLYPENGINE_SYSTEMS_ELSEWHERE ";CountSystem;"
#else
    #define SOLYPENGINE_SYSTEMS_ELSEWHERE ";CountSystem;ReportSystem;"
#endif
#include "ecs/Command.hpp"
#include "ecs/Declare.hpp"
#include "game/GameInterface.hpp"

extern "C" char const *solypengine_shared_headers()
{
    return PART == 1 && VERSION == 3 ? "others" : "same";
}

// The game's own, used by its systems: one for all of them.
extern "C" int& split_calls();

namespace split {

COMPONENT(Counter) {
    FIELD(int, count, 0)
    // Ticks seen by the CountSystem that ran last.
    FIELD(int, ticks, 0)
    // What `count` was when ReportSystem ran: after CountSystem or not.
    FIELD(int, reported, 0)
    char const *last = "nobody";
};

struct ReportSystem;

SYSTEM(CountSystem, ecs::Components<ecs::RdComp<>, ecs::RWComp<Counter>>) {
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
    int ticks = 0;
};

SYSTEM(ReportSystem, ecs::Components<ecs::RdComp<>, ecs::RWComp<Counter>>) {
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

#if PART == 1
void only_in_a_newer_game();

void CountSystem::setup([[maybe_unused]] ecs::SystemSetup& setup)
{
#if VERSION == 5
    setup.after<ReportSystem>();
#endif
}

void CountSystem::execute(float, Accessor sys, ecs::Command&)
{
#if VERSION == 4
    only_in_a_newer_game();
#endif
    ++ticks;
    ++split_calls();
    for (auto [entity, counter] : sys.query<Counter>()) {
        counter.count += VERSION == 1 ? 1 : 10;
        counter.ticks = ticks;
        counter.last = VERSION == 1 ? "version 1" : "version 2";
    }
}
#elif PART == 2
void ReportSystem::setup(ecs::SystemSetup& setup) { setup.after<CountSystem>(); }

void ReportSystem::execute(float, Accessor sys, ecs::Command&)
{
    for (auto [entity, counter] : sys.query<Counter>())
        counter.reported = counter.count;
}
#else
struct Game : GameInterface {
    void on_init(ecs::registry& reg) override { reg.create_entity(Counter{}); }
};
#endif

}

#if PART == 0
extern "C" int& split_calls()
{
    static int calls = 0;
    return calls;
}

extern "C" std::unique_ptr<GameInterface> starter()
{
    return std::make_unique<split::Game>();
}
#endif
