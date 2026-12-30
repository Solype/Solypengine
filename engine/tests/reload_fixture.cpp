// A tiny game for reload_tests, built twice: GENERATION 1, then 2, as if it
// had been changed and rebuilt while the engine ran.
#include "components/Transform.hpp"
#include "ecs/Command.hpp"
#include "ecs/Declare.hpp"
#include "game/GameInterface.hpp"
#include <string>
#include <vector>

namespace fixture {

COMPONENT(Counter) {
    FIELD(int, count, 0)
#if GENERATION > 1
    FIELD(int, added_since, 5)
#endif
};

// Template statics, polymorphic objects, events: what used to keep the
// library in memory, or could dangle once it's gone.
struct Ping {
    std::vector<std::string> words;
};

struct Notes {
    std::vector<std::string> lines;
};

SYSTEM(CountSystem, ecs::Components<ecs::RdComp<>, ecs::RWComp<Counter, ecs::Transform>>, ecs::Resources<Notes>, ecs::Events<Ping>) {
    void execute(float, Accessor sys, ecs::Command& command) override
    {
        for (auto [entity, counter] : sys.query<Counter>())
            counter.count += GENERATION;
        sys.resource<Notes>()->lines.push_back("tick");
        sys.event<Ping>()->send(Ping{ { "ping" } });
        command.create_entity(ecs::Transform{});
    }
};

#if GENERATION > 1
SYSTEM(AddedSinceSystem, ecs::Components<ecs::RdComp<>, ecs::RWComp<Counter>>) {
    void execute(float, Accessor sys, ecs::Command&) override
    {
        for (auto [entity, counter] : sys.query<Counter>())
            counter.added_since += 1;
    }
};
#endif

struct Game : GameInterface {
    void on_init(ecs::registry& reg) override
    {
        name = "fixture " + std::to_string(GENERATION);
        reg.emplace_resource<Notes>();
        reg.register_event<Ping>();
        // Registered already: what's declared is there before this.
        reg.create_entity(Counter{});
    }
};

}

extern "C" std::unique_ptr<GameInterface> starter()
{
    return std::make_unique<fixture::Game>();
}
