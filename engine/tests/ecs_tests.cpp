// Headless tests of the ECS core (ecs::registry): component arrays,
// entity ids and their recycling, resources, events. No window, no plugin.
// Run with `./build.sh test`, `ctest --test-dir build` or
// ./build/engine/ecs_tests.
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "systems/TransformSystem.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "ecs/Declare.hpp"
#include "ecs/LongTask.hpp"
#include "ecs/Registry.hpp"
#include "ecs/SystemContext.hpp"
#include "ecs/TypeId.hpp"
#include "graphics/SceneOccluders.hpp"
#include "systems/TickBehaviorSystem.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

// --- What ecs/Declare.hpp declares, registered by nobody else ---
namespace declared {

COMPONENT(Tag) {};

COMPONENT(Gun) {
    enum class Mode { Single, Burst };
    FIELD(float, cooldown, 0.25f, range(0.0f, 10.0f).step(0.5f))
    FIELD(int, ammo, 30)
    ENUM_FIELD(Mode, mode, Mode::Burst, "Single", "Burst")
    FIELD(glm::vec3, muzzle, glm::vec3(1.0f, 2.0f, 3.0f))
    FIELD(std::optional<ecs::entity>, target, std::nullopt, allow_recursion())
    READ_ONLY_FIELD(bool, hot, false)
    int hidden = 7;

    bool empty() const { return ammo == 0; }
    static void describe(ecs::ComponentDescription<Gun>& description)
    {
        description.property("half", [](Gun const& gun) { return gun.ammo / 2; },
            [](Gun& gun, int half) { gun.ammo = half * 2; });
    }
};

// Named against the order they must run in.
SYSTEM(ASecond, ecs::Components<ecs::RdComp<>, ecs::RWComp<Gun>>) {
    static void setup(ecs::SystemSetup& setup);
    void execute(float, Accessor sys, ecs::Command&) override;
};

SYSTEM(BFirst, ecs::Components<ecs::RdComp<>, ecs::RWComp<Gun>>) {
    void execute(float, Accessor sys, ecs::Command&) override
    {
        for (auto [entity, gun] : sys.query<Gun>())
            gun.ammo += 1;
    }
};

SYSTEM(CZeroth, ecs::Components<ecs::RdComp<>, ecs::RWComp<Gun>>) {
    static void setup(ecs::SystemSetup& setup) { setup.before<BFirst>(); }
    void execute(float, Accessor sys, ecs::Command&) override
    {
        for (auto [entity, gun] : sys.query<Gun>())
            gun.ammo = 4;
    }
};

SYSTEM(Never, ecs::Components<ecs::RdComp<>, ecs::RWComp<Gun>>) {
    static void setup(ecs::SystemSetup& setup) { setup.only_if([](ecs::registry&) { return false; }); }
    void execute(float, Accessor, ecs::Command&) override {}
};

void ASecond::setup(ecs::SystemSetup& setup) { setup.after<BFirst>(); }
void ASecond::execute(float, Accessor sys, ecs::Command&)
{
    for (auto [entity, gun] : sys.query<Gun>())
        gun.ammo *= 10;
}

}

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition, ...)                                                   \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(condition)) {                                                     \
            ++g_failures;                                                       \
            std::printf("  FAILED %s:%d: %s\n    ", __FILE__, __LINE__, #condition); \
            std::printf(__VA_ARGS__);                                           \
            std::printf("\n");                                                  \
        }                                                                       \
    } while (0)

struct Position { float x = 0.0f; };
struct Health { int points = 0; };
struct NeverRegistered {};
struct Score { int value = 0; };
struct Hit { int target = 0; };
struct Typed { char key = 0; };

void test_type_ids()
{
    std::size_t const position = ecs::detail::type_id<Position>();
    std::size_t const health = ecs::detail::type_id<Health>();
    CHECK(position != health, "two types share id %zu", position);
    CHECK(ecs::detail::type_id<Position>() == position, "id not stable");
    CHECK(ecs::detail::type_id_of(typeid(Health)) == health, "type_id_of disagrees with type_id");
}

void test_components()
{
    ecs::registry reg;
    auto &positions = reg.register_component<Position>();
    CHECK(&reg.register_component<Position>() == &positions, "registering twice made a new array");
    CHECK(&reg.get_components<Position>() == &positions, "get_components found another array");
    reg.register_component<Health>();

    ecs::entity e = reg.create_entity(Position{ 3.0f }, Health{ 7 });
    CHECK(reg.get_components<Position>()[e]->x == 3.0f, "position not stored");
    CHECK(reg.get_components<Health>()[e]->points == 7, "health not stored");

    reg.remove_component<Health>(e);
    CHECK(!reg.get_components<Health>().contains(e), "component not removed");
    CHECK(reg.get_components<Position>().contains(e), "other component removed too");

    bool threw = false;
    try {
        reg.get_components<NeverRegistered>();
    } catch (std::runtime_error const&) {
        threw = true;
    }
    CHECK(threw, "unregistered component didn't throw");
}

// used_indices stays exactly the set of held indices through re-inserts,
// swap-and-pop erases and copies.
void test_sparse_array_indices()
{
    sparse_array<int> array;
    for (std::size_t i = 0; i < 6; ++i)
        array.insert_at(i * 2, static_cast<int>(i));
    int const value = 42;
    array.insert_at(4, value);      // const& overload, already held
    array.emplace_at(4, 43);        // already held
    CHECK(array.used_indices().size() == 6, "re-insert duplicated an index: %zu", array.used_indices().size());

    array.erase(0);                 // first: swapped with the last
    array.erase(10);                // now in the middle
    array.erase(10);                // twice: no-op
    array.erase(3);                 // never held
    array.erase(100);               // out of range

    auto sorted = array.used_indices();
    std::sort(sorted.begin(), sorted.end());
    CHECK((sorted == std::vector<std::size_t>{ 2, 4, 6, 8 }), "wrong indices after erase");
    CHECK(array[4].value() == 43, "value lost by a swap");

    array.insert_at(0, 7);          // back in after an erase
    CHECK(array.used_indices().size() == 5 && array.contains(0), "re-insert after erase failed");

    sparse_array<int> copy = array;
    copy.erase(2);
    CHECK(copy.used_indices().size() == 4, "copy lost its indices: %zu", copy.used_indices().size());
    CHECK(array.used_indices().size() == 5 && array.contains(2), "erasing from a copy touched the original");
}

void test_entity_recycling()
{
    ecs::registry reg;
    reg.register_component<Position>();
    std::vector<ecs::entity> entities;
    for (int i = 0; i < 10; ++i)
        entities.push_back(reg.create_entity(Position{ float(i) }));
    CHECK(reg.alive_entity_count() == 10, "alive %zu", reg.alive_entity_count());
    CHECK(!reg.is_entity_valid(reg.entity_from_index(10)), "never created id is valid");

    reg.delete_entity(entities[7]);
    reg.delete_entity(entities[2]);
    CHECK(!reg.is_entity_valid(entities[2]) && !reg.is_entity_valid(entities[7]), "deleted id still valid");
    CHECK(reg.is_entity_valid(entities[3]), "untouched id invalid");
    CHECK(!reg.get_components<Position>().contains(entities[2]), "components survived deletion");
    CHECK(reg.alive_entity_count() == 8, "alive %zu", reg.alive_entity_count());

    // Lowest free id first, then fresh ones.
    ecs::entity const a = reg.create_entity();
    ecs::entity const b = reg.reserve_entity();
    ecs::entity const c = reg.create_entity();
    CHECK(std::size_t(a) == std::size_t(entities[2]) && std::size_t(b) == std::size_t(entities[7]),
        "recycled %zu, %zu", std::size_t(a), std::size_t(b));
    CHECK(a != entities[2] && b != entities[7], "a recycled handle equals the deleted one");
    CHECK(std::size_t(c) == 10, "fresh id %zu", std::size_t(c));
    CHECK(reg.is_entity_valid(a) && reg.is_entity_valid(b) && reg.is_entity_valid(c), "recycled/fresh id invalid");

    // Deleting twice is harmless.
    reg.delete_entity(c);
    reg.delete_entity(c);
    CHECK(!reg.is_entity_valid(c), "deleted id valid");
    CHECK(reg.alive_entity_count() == 10, "alive %zu", reg.alive_entity_count());
}

// A handle kept past its entity's deletion stays invalid once the index
// is reused, can't delete the new entity, and queries and
// entity_from_index hand out the current generation.
void test_entity_generations()
{
    ecs::registry reg;
    reg.register_component<Position>();
    ecs::entity const old = reg.create_entity(Position{ 1.0f });
    CHECK(old.generation() == 0, "fresh generation %u", old.generation());
    reg.delete_entity(old);

    ecs::entity const reused = reg.create_entity(Position{ 2.0f });
    CHECK(std::size_t(reused) == std::size_t(old), "index not reused: the checks below prove nothing");
    CHECK(reused.generation() == 1, "recycled generation %u", reused.generation());
    CHECK(!reg.is_entity_valid(old), "stale handle valid");
    CHECK(reg.is_entity_valid(reused), "new handle invalid");
    CHECK(old != reused, "stale handle equals the new one");
    CHECK(std::hash<ecs::entity>{}(old) != std::hash<ecs::entity>{}(reused), "same hash for both generations");
    CHECK(reg.entity_from_index(std::size_t(old)) == reused, "entity_from_index lost the generation");

    reg.delete_entity(old);
    CHECK(reg.is_entity_valid(reused), "a stale handle deleted the new entity");
    CHECK(reg.get_components<Position>()[reused]->x == 2.0f, "a stale delete touched the new components");

    ecs::SystemContext context(reg);
    std::size_t seen = 0;
    for (auto [e, position] : context.query<Position>()) {
        ++seen;
        CHECK(e == reused && reg.is_entity_valid(e), "query handed out a stale handle");
    }
    CHECK(seen == 1, "query saw %zu", seen);

    // A fabricated handle of an index never freed, at another generation.
    ecs::entity const fresh = reg.create_entity();
    CHECK(!reg.is_entity_valid(ecs::entity(std::size_t(fresh), 3)), "wrong generation valid on a fresh id");
}

// Render interpolation: placements blended (position and scale lerped,
// rotation slerped), only for what moved since a computed placement, and
// put back after Graphics.
void test_render_interpolation()
{
    auto placement = [](glm::vec3 position, float yaw_degrees, float scale) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
        m = glm::rotate(m, glm::radians(yaw_degrees), glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::scale(m, glm::vec3(scale));
    };
    auto near = [](glm::mat4 const& a, glm::mat4 const& b) {
        for (int c = 0; c < 4; ++c)
            if (glm::length(a[c] - b[c]) > 1e-4f)
                return false;
        return true;
    };
    glm::mat4 const from = placement({ 0.0f, 0.0f, 0.0f }, 0.0f, 2.0f);
    glm::mat4 const to = placement({ 10.0f, 0.0f, 4.0f }, 90.0f, 4.0f);
    CHECK(near(ecs::interpolate_placement(from, to, 0.0f), from), "t 0 isn't the start");
    CHECK(near(ecs::interpolate_placement(from, to, 1.0f), to), "t 1 isn't the end");
    CHECK(near(ecs::interpolate_placement(from, to, 0.5f), placement({ 5.0f, 0.0f, 2.0f }, 45.0f, 3.0f)),
        "halfway isn't halfway (45 degrees, scale 3)");
    glm::mat4 const mirror = glm::scale(glm::mat4(1.0f), glm::vec3(-1.0f, 1.0f, 1.0f));
    CHECK(near(ecs::interpolate_placement(mirror, to, 0.5f), to), "a mirror got blended");

    sparse_array<ecs::GlobalTransform> globals;
    ecs::GlobalTransform moving;
    moving.matrix = from;
    moving.placed = true;
    globals.insert_at(1, moving);
    ecs::GlobalTransform still = moving;
    globals.insert_at(2, still);
    ecs::GlobalTransform unplaced; // not computed by TransformSystem yet
    unplaced.matrix = from;
    globals.insert_at(3, unplaced);

    ecs::capture_previous_placements(globals);
    globals[1]->matrix = to;                  // the tick moves it...
    globals[3]->matrix = to;                  // ...and places this one
    globals[3]->placed = true;
    ecs::apply_interpolated_placements(globals, 0.5f);
    CHECK(near(globals[1]->matrix, placement({ 5.0f, 0.0f, 2.0f }, 45.0f, 3.0f)), "moving one not blended");
    CHECK(!globals[2]->interpolated && near(globals[2]->matrix, from), "still one touched");
    CHECK(!globals[3]->interpolated && near(globals[3]->matrix, to), "blended from a placement never computed");

    // Made during Graphics: not overwritten by the restore.
    ecs::GlobalTransform made;
    made.matrix = to;
    globals.insert_at(4, made);
    ecs::restore_tick_placements(globals);
    CHECK(near(globals[1]->matrix, to) && !globals[1]->interpolated, "tick placement not put back");
    CHECK(near(globals[4]->matrix, to), "restore touched an entity made during Graphics");

    // A frame without a tick: the same two placements, further along.
    ecs::apply_interpolated_placements(globals, 0.75f);
    CHECK(near(globals[1]->matrix, ecs::interpolate_placement(from, to, 0.75f)), "second frame lost the start");
    ecs::restore_tick_placements(globals);
    // Next tick: what it starts from is the last tick's.
    ecs::capture_previous_placements(globals);
    ecs::apply_interpolated_placements(globals, 0.5f);
    CHECK(!globals[1]->interpolated && near(globals[1]->matrix, to), "blended once it stopped");
}

// What the game writes: a Transform, its children; what is drawn of it.
void test_drawn_placements()
{
    ecs::registry reg;
    reg.register_component<ecs::Transform>();
    auto& globals = reg.register_component<ecs::GlobalTransform>();
    reg.register_component<components3d::AttachToBone>();
    auto& rotations = reg.register_component<ecs::DrawnRotation>();
    reg.systems().add_system(std::make_unique<TransformSystem>());
    reg.systems().build_dependencies();

    auto const player = reg.create_entity();
    reg.emplace_component<ecs::Transform>(player).set_local_position({ 10.0f, 0.0f, 0.0f });
    reg.emplace_component<ecs::GlobalTransform>(player);
    auto const camera = reg.create_entity();
    reg.emplace_component<ecs::Transform>(camera).set_local_position({ 0.0f, -4.0f, 2.0f });
    reg.emplace_component<ecs::GlobalTransform>(camera)._parent = player;
    auto const other = reg.create_entity();
    reg.emplace_component<ecs::Transform>(other).set_local_position({ 5.0f, 5.0f, 5.0f });
    reg.emplace_component<ecs::GlobalTransform>(other);
    auto transform = [&]() -> ecs::Transform& { return *reg.get_components<ecs::Transform>()[player]; };
    auto tick = [&] {
        ecs::capture_previous_placements(globals);
        reg.run_tick(0.016f);
    };
    auto at = [&](ecs::entity e, Vec3 expected) { return glm::length(globals[e]->get_position() - expected) < 1e-3f; };
    ecs::DrawnPlacements drawn;
    auto draw = [&](float alpha) {
        ecs::apply_interpolated_placements(globals, alpha, &drawn);
        ecs::apply_drawn_rotations(globals, rotations, [&](ecs::entity const& e) { return reg.is_entity_valid(e); }, &drawn);
    };
    tick();

    // Walking: halfway. Teleported: there at once, its child too.
    transform().set_local_position({ 20.0f, 0.0f, 0.0f });
    tick();
    draw(0.5f);
    CHECK(at(player, { 15.0f, 0.0f, 0.0f }) && at(camera, { 15.0f, -4.0f, 2.0f }), "a step not blended");
    ecs::restore_tick_placements(globals, &drawn);
    transform().teleport({ 500.0f, 0.0f, 0.0f });
    CHECK(transform().has_teleported(), "teleport not seen");
    tick();
    CHECK(!transform().has_teleported(), "teleport seen twice");
    draw(0.5f);
    CHECK(at(player, { 500.0f, 0.0f, 0.0f }) && at(camera, { 500.0f, -4.0f, 2.0f }), "a teleport drawn on its way");
    ecs::restore_tick_placements(globals, &drawn);
    transform().set_local_position({ 510.0f, 0.0f, 0.0f });
    tick();
    draw(0.5f);
    CHECK(at(player, { 505.0f, 0.0f, 0.0f }), "no blend after a teleport");
    ecs::restore_tick_placements(globals, &drawn);

    // Turned as drawn, around where it is drawn, and back.
    reg.emplace_component<ecs::DrawnRotation>(player).rotation = glm::angleAxis(glm::radians(90.0f), Vec3{ 0.0f, 0.0f, 1.0f });
    draw(0.5f);
    CHECK(at(player, { 505.0f, 0.0f, 0.0f }) && at(camera, { 509.0f, 0.0f, 2.0f }), "the camera didn't turn with the player");
    CHECK(at(other, { 5.0f, 5.0f, 5.0f }), "something else turned");
    ecs::restore_tick_placements(globals, &drawn);
    CHECK(at(player, { 510.0f, 0.0f, 0.0f }) && at(camera, { 510.0f, -4.0f, 2.0f }), "the tick's placements are lost");
    // Nothing moves: still turned, still put back.
    tick();
    draw(0.3f);
    CHECK(at(camera, { 514.0f, 0.0f, 2.0f }), "not turned when still");
    ecs::restore_tick_placements(globals, &drawn);
    CHECK(at(camera, { 510.0f, -4.0f, 2.0f }), "not put back when still");
    rotations[player]->enabled = false;
    draw(0.3f);
    CHECK(at(camera, { 510.0f, -4.0f, 2.0f }), "turned while off");
    ecs::restore_tick_placements(globals, &drawn);

    // Parents in a circle: it ends.
    rotations[player]->enabled = true;
    globals[player]->_parent = camera;
    draw(0.5f);
    ecs::restore_tick_placements(globals, &drawn);
}

// Command::create_entity reserves ids from Game systems running in
// parallel while others check validity: mostly an ASan smoke test.
void test_concurrent_reserve()
{
    ecs::registry reg;
    for (int i = 0; i < 2000; ++i)
        reg.create_entity();
    for (int i = 0; i < 2000; i += 2)
        reg.delete_entity(reg.entity_from_index(i));

    std::vector<std::thread> threads;
    std::vector<std::vector<std::size_t>> reserved(4);
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&, t]() {
            for (int i = 0; i < 500; ++i)
                reserved[t].push_back(reg.reserve_entity());
        });
    std::size_t valid = 0;
    for (int round = 0; round < 50; ++round)
        for (std::size_t i = 0; i < 3000; ++i)
            valid += reg.is_entity_valid(reg.entity_from_index(i));
    for (auto &thread : threads)
        thread.join();

    std::vector<std::size_t> all;
    for (auto const& ids : reserved)
        all.insert(all.end(), ids.begin(), ids.end());
    std::sort(all.begin(), all.end());
    CHECK(std::adjacent_find(all.begin(), all.end()) == all.end(), "an id was handed out twice");
    std::size_t invalid = 0;
    for (auto id : all)
        invalid += !reg.is_entity_valid(reg.entity_from_index(id));
    CHECK(invalid == 0, "%zu reserved ids invalid", invalid);
    CHECK(reg.alive_entity_count() == 3000, "alive %zu", reg.alive_entity_count());
    (void)valid;
}

void test_resources()
{
    ecs::registry reg;
    CHECK(!reg.resource<Score>().is_valid(), "missing resource is valid");
    CHECK(!reg.has_resource<Score>(), "has_resource before emplace");

    reg.emplace_resource<Score>(Score{ 4 });
    auto score = reg.resource<Score>();
    CHECK(score.is_valid() && score->value == 4, "resource not found");
    score->value = 9;
    CHECK(reg.resource<Score>()->value == 9, "resource not shared");

    reg.emplace_resource<Score>(Score{ 1 });
    CHECK(reg.resource<Score>()->value == 1, "re-emplace didn't replace");

    reg.remove_resource<Score>();
    CHECK(!reg.resource<Score>().is_valid() && !reg.has_resource<Score>(), "removed resource still found");
}

void test_events()
{
    ecs::registry reg;
    CHECK(!reg.event<Hit>().is_valid(), "unregistered event is valid");
    reg.register_event<Hit>();
    auto hits = reg.event<Hit>();
    CHECK(hits.is_valid(), "registered event not found");
    hits->send({ 3 });
    hits->send({ 5 });
    CHECK(reg.event<Hit>()->read().size() == 2, "events not queued");
}

void test_event_scopes()
{
    ecs::registry reg;
    reg.register_event<Hit>();
    reg.register_event<Typed>(ecs::EventScope::Frame);
    reg.event<Hit>()->send({ 1 });
    reg.event<Typed>()->send({ 'a' });

    reg.run_input_systems(0.0f);
    CHECK(reg.event<Hit>()->read().size() == 1, "input phase cleared a tick event");
    reg.run_tick(0.0f);
    CHECK(reg.event<Hit>()->read().empty(), "tick event survived its tick");
    CHECK(reg.event<Typed>()->read().size() == 1, "tick cleared a frame event");
    reg.run_tick(0.0f);
    reg.run_update_systems(0.0f);
    CHECK(reg.event<Typed>()->read().size() == 1, "frame event cleared before graphics");
    reg.run_graphics_systems(0.0f);
    CHECK(reg.event<Typed>()->read().empty(), "frame event survived its frame");
}

// Each tick creates one Position entity through Command and records how
// many it saw: the next tick must see what the previous one created.
class SpawnEveryTick : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<Position>>> {
public:
    std::vector<std::size_t> seen;

    void execute(float, Accessor sys, ecs::Command &command) override
    {
        std::size_t count = 0;
        for ([[maybe_unused]] auto [e, position] : sys.query<Position>())
            ++count;
        seen.push_back(count);
        command.create_entity(Position{ 1.0f });
    }
};

void test_commands_flush_per_tick()
{
    ecs::registry reg;
    reg.register_component<Position>();
    auto system = std::make_unique<SpawnEveryTick>();
    auto *spawner = system.get();
    reg.systems().add_system(std::move(system));
    reg.systems().build_dependencies();

    reg.run_input_systems(0.0f);
    reg.run_tick(0.0f);
    reg.run_tick(0.0f);
    reg.run_tick(0.0f);
    reg.run_update_systems(0.0f);
    reg.run_graphics_systems(0.0f);
    CHECK(spawner->seen == (std::vector<std::size_t>{ 0, 1, 2 }), "ticks saw %zu/%zu/%zu entities",
        spawner->seen.size() > 0 ? spawner->seen[0] : 99,
        spawner->seen.size() > 1 ? spawner->seen[1] : 99,
        spawner->seen.size() > 2 ? spawner->seen[2] : 99);
}

void test_tick_behavior()
{
    ecs::registry reg;
    reg.register_component<Position>();
    reg.register_component<ecs::TickBehavior>();
    auto system = std::make_unique<SpawnEveryTick>();
    auto *game = system.get();
    reg.systems().add_system(std::move(system));
    reg.systems().add_system(std::make_unique<TickBehaviorSystem>(reg));
    reg.systems().build_dependencies();

    // Its own state, kept from a tick to the next; spawns, then goes.
    int calls = 0;
    float total = 0.0f;
    ecs::entity const spawner = reg.create_entity();
    reg.emplace_component<ecs::TickBehavior>(spawner,
        [&, mine = 0](ecs::registry& all, ecs::entity self, float dt, ecs::Command& command) mutable {
            CHECK(&all == &reg && self == spawner, "called for #%zu", static_cast<std::size_t>(self));
            ++calls;
            total += dt;
            command.create_entity(Position{ 1.0f });
            if (++mine == 2)
                command.delete_entity(self);
        });
    // Nothing to call: what the editor's "add" makes.
    reg.create_entity(ecs::TickBehavior{});

    reg.run_tick(0.0f);
    CHECK(calls == 0, "called while paused");
    reg.run_tick(0.5f);
    reg.run_tick(0.5f);
    reg.run_tick(0.5f);
    CHECK(calls == 2 && total == 1.0f, "%d calls, %f s", calls, total);
    CHECK(!reg.is_entity_valid(spawner) || !reg.get_components<ecs::TickBehavior>().contains(spawner), "still there");
    // What it creates is there for the same tick's Game systems, which add
    // one each tick themselves.
    CHECK(game->seen == (std::vector<std::size_t>{ 0, 2, 4, 5 }), "the Game system saw %zu after the first call",
        game->seen.size() > 1 ? game->seen[1] : 99);
}

// Counts its runs into a counter that outlives it (an unloaded system is
// destroyed).
template<typename Component>
class CountRuns : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<Component>>> {
public:
    explicit CountRuns(int& runs) : _runs(runs) {}
    void execute(float, typename CountRuns::Accessor, ecs::Command&) override { ++_runs; }

private:
    int& _runs;
};

// Waits a moment for the other one: whether they were ever running together.
template<typename Access>
class Meets : public ecs::BaseSystem<Access> {
public:
    Meets(std::atomic<int>& inside, std::atomic<bool>& met) : _inside(inside), _met(met) {}
    void execute(float, typename Meets::Accessor, ecs::Command&) override
    {
        ++_inside;
        for (int i = 0; i < 100 && !_met; ++i) {
            if (_inside == 2)
                _met = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        --_inside;
    }

private:
    std::atomic<int>& _inside;
    std::atomic<bool>& _met;
};

// What is only read is given const, what is written isn't.
class ReadsOne : public ecs::BaseSystem<ecs::Components<ecs::RdComp<Position>, ecs::RWComp<Health>>> {
public:
    explicit ReadsOne(bool& good) : _good(good) {}
    void execute(float, Accessor sys, ecs::Command&) override
    {
        _good = false;
        for (auto [entity, position, health] : sys.query<Position, Health>()) {
            static_assert(std::is_same_v<decltype(position), Position const&> && std::is_same_v<decltype(health), Health&>);
            static_assert(std::is_same_v<decltype(sys.get<Position>(entity)), std::optional<Position> const&>);
            static_assert(std::is_same_v<decltype(sys.get<Health>(entity)), std::optional<Health>&>);
            static_assert(std::is_same_v<decltype(sys.components<Position>()), sparse_array<Position> const&>);
            // The last entity never had one: nothing, and no room made for it.
            auto const& positions = sys.components<Position>();
            std::size_t const before = positions.size();
            ecs::entity const last = sys.entity_from_index(sys.entity_count() - 1);
            _good = sys.get<Position>(entity).has_value() && !sys.get<Position>(last) && !positions[last] && positions.size() == before;
        }
    }

private:
    bool& _good;
};

void test_reads_are_const()
{
    ecs::registry reg;
    reg.register_component<Position>();
    reg.register_component<Health>();
    auto const entity = reg.create_entity();
    reg.emplace_component<Position>(entity);
    reg.emplace_component<Health>(entity);
    for (int i = 0; i < 50; ++i)
        reg.create_entity();
    bool good = false;
    reg.systems().add_system(std::make_unique<ReadsOne>(good));
    reg.systems().build_dependencies(false);
    reg.run_tick(0.1f);
    CHECK(good, "reading one that isn't there isn't nothing, or makes room");
}

template<typename A, typename B>
bool run_together()
{
    ecs::registry reg;
    reg.register_component<Position>();
    std::atomic<int> inside = 0;
    std::atomic<bool> met = false;
    reg.systems().add_system(std::make_unique<Meets<A>>(inside, met));
    reg.systems().add_system(std::make_unique<Meets<B>>(inside, met));
    reg.systems().build_dependencies(false);
    reg.run_tick(0.1f);
    return met;
}

void test_readers_together()
{
    using Reads = ecs::Components<ecs::RdComp<Position>, ecs::RWComp<>>;
    using Writes = ecs::Components<ecs::RdComp<>, ecs::RWComp<Position>>;
    CHECK((run_together<Reads, Reads>()), "two that only read wait for each other");
    CHECK((!run_together<Reads, Writes>()), "one writes while another reads");
    CHECK((!run_together<Writes, Reads>()), "one reads while another writes");
    CHECK((!run_together<Writes, Writes>()), "two write at once");

    // Gone with its component, though it only reads it.
    ecs::registry reg;
    reg.register_component<Position>();
    std::atomic<int> inside = 0;
    std::atomic<bool> met = false;
    reg.systems().add_system(std::make_unique<Meets<Reads>>(inside, met));
    CHECK(reg.systems().remove_systems_using(typeid(Position)).size() == 1, "a reader stays without its component");
}

// Each entity once, on several threads, each with a share of the list.
void test_foreach()
{
    for (int const count : { 0, 1, 2, 3, 5, 49, 50, 100, 1003 }) {
        ecs::registry reg;
        reg.register_component<Position>();
        reg.register_component<Health>();
        std::vector<ecs::entity> all;
        for (int i = 0; i < count; ++i) {
            all.push_back(reg.create_entity(Position{ 0.0f }));
            if (i % 3 != 0)
                reg.emplace_component<Health>(all.back(), Health{ i });
        }
        // Holes, and a list out of order.
        for (int i = 0; i < count; i += 7)
            reg.delete_entity(all[static_cast<std::size_t>(i)]);
        for (int i = 0; i < count; i += 7)
            reg.create_entity(Position{ 0.0f });

        ecs::SystemContext context(reg);
        std::vector<std::pair<std::size_t, int>> wanted, found;
        for (auto [e, position, health] : context.query<Position, Health const>())
            wanted.emplace_back(e, health.points);

        auto shared = context.query<Position, Health const>();
        for (std::size_t part = 0; part < 16; ++part)
            for (auto it = shared.split(part, 16); it != shared.split(part + 1, 16); ++it)
                found.emplace_back(std::get<0>(*it), std::get<2>(*it).points);
        CHECK(found == wanted, "the 16 shares of %d aren't the whole", count);

        std::mutex mutex;
        std::set<std::thread::id> threads;
        for (int again = 0; again < 50; ++again)
            context.foreach<Position, Health const>([&](ecs::entity, Position& position, Health const& health) {
                position.x += static_cast<float>(health.points);
                std::lock_guard<std::mutex> lock(mutex);
                threads.insert(std::this_thread::get_id());
            });
        bool once = true;
        for (auto [e, position, health] : context.query<Position, Health const>())
            once = once && position.x == 50.0f * static_cast<float>(health.points);
        CHECK(once, "not each of %d once", count);
        CHECK(count >= 50 ? threads.size() > 1 : threads.empty() || threads == std::set{ std::this_thread::get_id() }, "%zu threads for %d", threads.size(), count);
    }

    // Two systems at once, each with its own.
    ecs::registry reg;
    reg.register_component<Position>();
    reg.register_component<Health>();
    for (int i = 0; i < 200; ++i)
        reg.create_entity(Position{ 0.0f }, Health{ 0 });
    auto const run = [&reg](auto component, auto change) {
        ecs::SystemContext context(reg);
        for (int again = 0; again < 200; ++again)
            context.foreach<decltype(component)>([&](ecs::entity, auto& one) { change(one); });
    };
    {
        std::jthread first(run, Position{}, [](Position& one) { one.x += 1.0f; });
        std::jthread second(run, Health{}, [](Health& one) { ++one.points; });
    }
    bool both = true;
    for (auto [e, position, health] : ecs::SystemContext(reg).query<Position, Health>())
        both = both && position.x == 200.0f && health.points == 200;
    CHECK(both, "two at once get in each other's way");
}

void test_unload_owner()
{
    ecs::registry reg;
    int engine_before = 0;
    int engine_after = 0;
    int owned = 0;

    reg.register_component<Position>();
    auto before = reg.systems().add_system(std::make_unique<CountRuns<Position>>(engine_before));
    auto after = reg.systems().add_system(std::make_unique<CountRuns<Position>>(engine_after));

    // A plugin, ordered between two engine systems (like physics around
    // TransformSystem).
    reg.begin_owner("plugin");
    reg.register_component<Health>();
    reg.emplace_resource<Score>();
    reg.register_event<Hit>();
    auto plugin = reg.systems().add_system(std::make_unique<CountRuns<Health>>(owned));
    plugin.depends_on(before);
    after.depends_on(plugin);
    reg.end_owner();
    // Registered again outside the owner: still the plugin's.
    reg.register_component<Health>();

    ecs::entity const e = reg.create_entity(Position{ 3.0f }, Health{ 10 });
    reg.systems().build_dependencies(false);
    reg.run_tick(0.0f);
    CHECK(engine_before == 1 && owned == 1 && engine_after == 1, "runs before unload: %d/%d/%d",
        engine_before, owned, engine_after);

    reg.unload_owner("plugin");
    reg.run_tick(0.0f);
    reg.run_tick(0.0f);
    CHECK(owned == 1, "unloaded system ran %d times", owned);
    CHECK(engine_before == 3 && engine_after == 3, "engine systems ran %d/%d times, expected 3/3",
        engine_before, engine_after);

    bool health_gone = false;
    try {
        reg.get_components<Health>();
    } catch (std::runtime_error const&) {
        health_gone = true;
    }
    CHECK(health_gone, "Health still registered");
    CHECK(!reg.resource<Score>().is_valid(), "Score still there");
    CHECK(!reg.event<Hit>().is_valid(), "Hit still registered");
    CHECK(reg.is_entity_valid(e) && reg.get_components<Position>()[e] && reg.get_components<Position>()[e]->x == 3.0f,
        "the entity or its Position didn't survive");

    // Unloading what's not there, or an owner twice, does nothing.
    reg.unload_owner("plugin");
    reg.unload_owner("nobody");
    reg.run_tick(0.0f);
    CHECK(engine_before == 4 && engine_after == 4, "engine systems ran %d/%d times, expected 4/4",
        engine_before, engine_after);

    reg.delete_all_entities();
    CHECK(reg.alive_entity_count() == 0, "%zu entities left", reg.alive_entity_count());
}

// Runs once, then asks for its own type to be unloaded.
class UnloadsItself : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<Position>>> {
public:
    explicit UnloadsItself(int& runs) : _runs(runs) {}
    void execute(float, Accessor, ecs::Command& command) override
    {
        ++_runs;
        command.unload_system<UnloadsItself>();
    }

private:
    int& _runs;
};

void test_unload_features()
{
    ecs::registry reg;
    int positions = 0;
    int healths = 0;
    int typed = 0;
    int by_id = 0;
    int itself = 0;

    reg.register_component<Position>();
    reg.register_component<Health>();
    reg.systems().add_system(std::make_unique<CountRuns<Position>>(positions));
    reg.systems().add_system(std::make_unique<CountRuns<Health>>(healths));
    reg.systems().add_system(std::make_unique<CountRuns<Typed>>(typed));
    auto id = reg.systems().add_system(std::make_unique<CountRuns<Score>>(by_id));
    reg.systems().add_system(std::make_unique<UnloadsItself>(itself));
    ecs::entity const e = reg.create_entity(Position{ 1.0f }, Health{ 5 });
    reg.systems().build_dependencies(false);

    reg.run_tick(0.0f);
    reg.run_tick(0.0f);
    CHECK(itself == 1, "a system unloading itself through Command ran %d times", itself);

    CHECK(reg.unload_system<CountRuns<Typed>>() == 1, "unload_system<T> didn't find it");
    CHECK(reg.unload_system<CountRuns<Typed>>() == 0, "unload_system<T> found it twice");
    CHECK(reg.unload_system(id), "unload_system(id) didn't find it");
    reg.run_tick(0.0f);
    CHECK(typed == 2 && by_id == 2, "unloaded systems ran %d/%d times", typed, by_id);

    // Health goes, with the system declaring it; Position and its system stay.
    reg.unload_component<Health>();
    reg.unload_component<NeverRegistered>();
    reg.run_tick(0.0f);
    CHECK(healths == 3, "the system using an unloaded component ran %d times", healths);
    CHECK(positions == 4, "the other system ran %d times, expected 4", positions);
    CHECK(reg.get_components<Position>()[e] && reg.is_entity_valid(e), "the entity lost its Position");

    // Registered again: there, empty.
    reg.register_component<Health>();
    CHECK(!reg.get_components<Health>()[e], "Health came back with its old values");
}

// A box standing at gameplay `at`, `size` = (width x, depth y, height z).
ecs::GlobalTransform placed_at(glm::vec3 at)
{
    ecs::GlobalTransform global{};
    global.matrix = glm::mat4(1.0f);
    global.matrix[3] = glm::vec4(at, 1.0f);
    return global;
}

void test_declared()
{
    ecs::registry reg;
    auto const& library = *solypengine_declarations();
    CHECK(library.components.size() == 2 && library.systems.size() == 4, "%zu components, %zu systems",
        library.components.size(), library.systems.size());

    reg.begin_owner("game");
    library.register_components(reg);
    library.add_systems(reg);
    // Again, as a library including another one's headers does.
    library.register_components(reg);
    library.add_systems(reg);
    reg.end_owner();
    reg.systems().build_dependencies(false);

    auto infos = reg.component_infos();
    CHECK(infos.size() == 2 && infos[0]->name == "declared::Gun" && infos[1]->name == "declared::Tag", "%zu infos", infos.size());
    ecs::ComponentInfo const& info = *infos[0];
    char const *const names[] = { "cooldown", "ammo", "mode", "muzzle", "target", "hot", "half" };
    CHECK(info.add && infos[1]->add, "can't be added without its type");
    CHECK(info.described && info.fields.size() == std::size(names), "%zu fields", info.fields.size());
    for (std::size_t i = 0; i < std::min(info.fields.size(), std::size(names)); ++i)
        CHECK(info.fields[i].name == names[i], "field %zu is %s", i, info.fields[i].name.c_str());
    CHECK(info.fields[0].max == 10.0f && info.fields[0].step == 0.5f, "options lost");
    CHECK(info.fields[2].labels.size() == 2 && info.fields[4].is_entity && info.fields[4].allow_recursion
        && !info.fields[5].set, "wrong fields");

    // Still a plain struct.
    declared::Gun const made{ .ammo = 3 };
    CHECK(made.ammo == 3 && made.cooldown == 0.25f && made.mode == declared::Gun::Mode::Burst && made.hidden == 7
        && made.muzzle.z == 3.0f && !made.empty(), "wrong values");
    CHECK(std::is_empty_v<declared::Tag> && std::is_trivially_copyable_v<declared::Gun>, "bigger than it was written");

    ecs::entity const e = reg.create_entity(declared::Gun{});
    info.fields[6].set(info.find(reg, e), std::int64_t{ 8 });
    CHECK(reg.get_components<declared::Gun>()[e]->ammo == 16, "property not set");
    // (4 + 1) * 10: once each, in order.
    reg.run_tick(0.1f);
    CHECK(reg.get_components<declared::Gun>()[e]->ammo == 50, "systems gave %d", reg.get_components<declared::Gun>()[e]->ammo);
    CHECK(!reg.systems().find_system<declared::Never>(), "added against its condition");

    reg.unload_owner("game");
    CHECK(reg.component_infos().empty() && !reg.systems().find_system<declared::BFirst>(), "they outlive their owner");
}

void test_scene_occluders()
{
    renderer::SceneOccluders scene;
    // A 20 x 20 x 40 wall (gameplay x, y, z) centered on x = 100.
    components3d::Cuboid wall;
    wall.size = { 20.0f, 40.0f, 20.0f }; // render (x, y = height, z)
    scene.boxes.push_back({ 7, glm::inverse(renderer::cuboid_render_matrix(placed_at({ 100.0f, 0.0f, 0.0f }), wall)) });

    // Along +x at mid-height: hits its near face, x = 90.
    auto hit = scene.raycast({ 0.0f, 0.0f, 20.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(hit && std::abs(hit->distance - 90.0f) < 1e-3f && hit->entity == 7, "box hit at %f",
        hit ? hit->distance : -1.0f);
    // Over it (it is 40 tall), short of it, ignored: nothing.
    CHECK(!scene.raycast({ 0.0f, 0.0f, 50.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f), "hit over the box");
    CHECK(!scene.raycast({ 0.0f, 0.0f, 20.0f }, { 1.0f, 0.0f, 0.0f }, 80.0f), "hit beyond max_distance");
    CHECK(!scene.raycast({ 0.0f, 0.0f, 20.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f, { 7 }), "ignored box hit");

    // A marker behind the wall is out of sight; one on its top isn't.
    CHECK(!scene.in_sight({ 0.0f, 0.0f, 20.0f }, { 200.0f, 0.0f, 20.0f }), "seen through the box");
    CHECK(scene.in_sight({ 0.0f, 0.0f, 60.0f }, { 100.0f, 0.0f, 40.5f }), "marker on top hidden");

    // A turned box: 45 degrees around z, hit on its edge, sqrt(2) * 10
    // from its center.
    ecs::GlobalTransform turned = placed_at({ 0.0f, 100.0f, 0.0f });
    turned.matrix = glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    turned.matrix[3] = glm::vec4(0.0f, 100.0f, 0.0f, 1.0f);
    scene.boxes.push_back({ 8, glm::inverse(renderer::cuboid_render_matrix(turned, wall)) });
    hit = scene.raycast({ 0.0f, 0.0f, 20.0f }, { 0.0f, 1.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->entity == 8 && std::abs(hit->distance - (100.0f - 10.0f * std::sqrt(2.0f))) < 1e-2f,
        "turned box hit at %f", hit ? hit->distance : -1.0f);

    // A ball, and a finite floor.
    scene.balls.push_back({ 9, renderer::swap_yz({ -100.0f, 0.0f, 20.0f }), 10.0f });
    hit = scene.raycast({ 0.0f, 0.0f, 20.0f }, { -1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->entity == 9 && std::abs(hit->distance - 90.0f) < 1e-3f, "ball hit at %f",
        hit ? hit->distance : -1.0f);
    scene.floors.push_back({ 10, 0.0f, { 0.0f, 0.0f }, { 50.0f, 50.0f }, false });
    CHECK(scene.raycast({ 0.0f, 0.0f, 20.0f }, { 0.0f, 0.0f, -1.0f }, 1000.0f), "floor missed");
    CHECK(!scene.raycast({ 0.0f, -300.0f, 20.0f }, { 0.0f, 0.0f, -1.0f }, 1000.0f), "hit past the floor's edge");
}

enum class Mood : std::uint8_t { Calm, Angry };

struct Described {
    float speed = 1.5f;
    std::uint8_t lives = 3;
    Mood mood = Mood::Calm;
    glm::vec3 home{ 0.0f };
    bool ready = false;

    int hidden() const { return _hidden; }
    void set_hidden(int value) { _hidden = value; }

private:
    int _hidden = 4;
};

struct NoDefault {
    explicit NoDefault(int v) : value(v) {}
    int value;
};

void test_component_descriptions()
{
    ecs::registry reg;
    reg.register_component<Position>();
    reg.register_component<NoDefault>();
    reg.begin_owner("game");
    reg.describe_component<Described>()
        .field("speed", &Described::speed).range(0.0f, 10.0f).step(0.5f)
        .field("lives", &Described::lives)
        .enumeration("mood", &Described::mood, { "Calm", "Angry" })
        .field("home", &Described::home)
        .read_only("ready", &Described::ready)
        .property("hidden", [](Described const& d) { return d.hidden(); },
            [](Described& d, int v) { d.set_hidden(v); });
    reg.end_owner();

    auto infos = reg.component_infos();
    CHECK(infos.size() == 3, "%zu infos", infos.size());
    CHECK(!infos[0]->described && infos[0]->fields.empty(), "Position described by nobody");
    CHECK(infos[0]->short_name() == "Position", "named %s", infos[0]->short_name().c_str());
    CHECK(infos[1]->add == nullptr, "a type with no default constructor can be added");

    ecs::ComponentInfo const& info = *infos[2];
    CHECK(info.described && info.fields.size() == 6, "%zu fields", info.fields.size());
    CHECK(info.fields[0].max == 10.0f && info.fields[0].step == 0.5f, "range or step lost");
    CHECK(info.fields[2].labels.size() == 2, "enum labels lost");
    CHECK(!info.fields[4].set, "a read-only field can be set");

    ecs::entity const e = reg.create_entity();
    CHECK(info.find(reg, e) == nullptr, "found on an entity without it");
    info.add(reg, e);
    void *component = info.find(reg, e);
    CHECK(component != nullptr, "add did nothing");
    CHECK(std::get<float>(info.fields[0].get(component)) == 1.5f, "wrong float");
    CHECK(std::get<std::int64_t>(info.fields[5].get(component)) == 4, "wrong property");

    info.fields[0].set(component, 7.0f);
    info.fields[1].set(component, std::int64_t{ 300 });
    info.fields[2].set(component, std::int64_t{ 1 });
    info.fields[3].set(component, glm::vec3{ 1.0f, 2.0f, 3.0f });
    info.fields[5].set(component, std::int64_t{ -9 });
    Described const& value = *reg.get_components<Described>()[e];
    CHECK(value.speed == 7.0f, "float not set");
    CHECK(value.lives == 255, "300 in a byte gave %d", value.lives);
    CHECK(value.mood == Mood::Angry, "enum not set");
    CHECK(value.home.z == 3.0f, "vector not set");
    CHECK(value.hidden() == -9, "property not set");

    info.remove(reg, e);
    CHECK(info.find(reg, e) == nullptr, "remove did nothing");
    CHECK(reg.entity_id_limit() == 1, "id limit %zu", reg.entity_id_limit());

    // Its functions are the owner's code: gone with it.
    reg.unload_owner("game");
    CHECK(reg.component_infos().size() == 2, "description outlived its owner");
}

}

namespace {

ecs::LongTask count_to(int end, int& reached)
{
    for (int i = 1; i <= end; ++i) {
        reached = i;
        co_yield 10;
    }
}
ecs::LongTask twice(int end, int& reached)
{
    for (int i = 0; i < 2; ++i)
        for (ecs::LongTask part = count_to(end, reached); !part.advance(1);)
            co_yield part.last();
}
ecs::LongTask throws_after(int parts)
{
    for (int i = 0; i < parts; ++i)
        co_yield 1;
    throw std::runtime_error("no");
}
struct Gone {
    int& count;
    ~Gone() { ++count; }
};
ecs::LongTask holds(int& gone)
{
    Gone const one{ gone };
    for (;;)
        co_yield 0;
}

void test_long_task()
{
    ecs::LongTask none;
    CHECK(none.done() && !none.advance(100) && !none.finish(), "nothing to do, and it ends");

    int reached = 0;
    ecs::LongTask task = count_to(5, reached);
    CHECK(!task.done() && reached == 0, "it began by itself");
    CHECK(!task.advance(20) && reached == 2, "20 took it to %d", reached);
    CHECK(!task.advance(1) && reached == 3, "a part is the least: %d", reached);
    CHECK(!task.advance(15) && reached == 5, "15 is two parts: %d", reached);
    CHECK(task.advance(1) && task.done() && !task.advance(1), "it ends once");

    int inner = 0, ticks = 0;
    task = twice(3, inner);
    while (!task.advance(20))
        ++ticks;
    CHECK(ticks == 3 && inner == 3, "%d ticks for 60", ticks);

    // Moved, dropped half way, and one that says it does nothing.
    int gone = 0;
    {
        ecs::LongTask first = holds(gone);
        CHECK(!first.advance(3) && gone == 0, "gone too soon");
        ecs::LongTask second = std::move(first);
        CHECK(first.done() && !second.done() && gone == 0, "moved, not gone");
        second = count_to(1, reached);
        CHECK(gone == 1, "replaced: gone %d times", gone);
        first = holds(gone);
        first.advance(1);
    }
    CHECK(gone == 2, "gone %d times", gone);

    task = throws_after(2);
    CHECK(!task.advance(2), "it ends before it throws");
    bool threw = false;
    try {
        task.advance(1);
    } catch (std::runtime_error const&) {
        threw = true;
    }
    CHECK(threw && task.done(), "what it throws is lost");
}

}

int main()
{
    struct Test {
        char const* name;
        void (*run)();
    };
    Test const tests[] = {
        { "type ids", test_type_ids },
        { "components", test_components },
        { "sparse array indices", test_sparse_array_indices },
        { "entity recycling", test_entity_recycling },
        { "entity generations", test_entity_generations },
        { "render interpolation", test_render_interpolation },
        { "drawn placements", test_drawn_placements },
        { "concurrent reserve", test_concurrent_reserve },
        { "readers together", test_readers_together },
        { "reads are const", test_reads_are_const },
        { "foreach", test_foreach },
        { "resources", test_resources },
        { "events", test_events },
        { "event scopes", test_event_scopes },
        { "commands flush per tick", test_commands_flush_per_tick },
        { "tick behavior", test_tick_behavior },
        { "long task", test_long_task },
        { "unload owner", test_unload_owner },
        { "unload features", test_unload_features },
        { "component descriptions", test_component_descriptions },
        { "declared components and systems", test_declared },
        { "scene occluders", test_scene_occluders },
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
