// Headless tests of going from one scene to another (scenes::Scenes), on
// files written here. No window, no plugin loaded. Run with `./build.sh test`
// or ctest.
#include "components/GlobalTransform.hpp"
#include "components/Name.hpp"
#include "components/NativeDescriptions.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "scenes/Scenes.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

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

constexpr char const *kDirectory = "scenes_tests_files";

struct Chaser {
    std::optional<ecs::entity> prey;
};

std::string read(std::string const& name)
{
    std::ifstream in(std::string(kDirectory) + "/" + name + ".json", std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

struct World {
    ecs::registry reg;
    scenes::Scenes *scenes;
    std::vector<std::string> opened;

    World()
    {
        std::filesystem::remove_all(kDirectory);
        std::filesystem::create_directory(kDirectory);
        // The same ids in both.
        write("one", R"({ "version": 1, "entities": [
            { "id": 1, "name": "One", "components": { "ecs::Transform": { "position": [1, 0, 0] } } },
            { "id": 2, "name": "One's child", "parent": 1, "components": { "ecs::Transform": {} } } ] })");
        write("two", R"({ "version": 1, "entities": [
            { "id": 1, "name": "Two", "components": { "ecs::Transform": { "position": [2, 0, 0] } } } ] })");
        write("broken", "{ \"version\": 1,");
        std::ofstream(std::string(kDirectory) + "/notes.txt") << "not a scene";

        describe_native_components(reg);
        reg.register_component<ecs::SceneObject>();
        reg.describe_component<scenes::Persistent>();
        reg.describe_component<Chaser>().select_entity("prey", &Chaser::prey);
        reg.emplace_resource<assets::AssetStore>();
        reg.emplace_resource<ecs::SceneDraft>();
        scenes = &reg.emplace_resource<scenes::Scenes>();
        reg.emplace_resource<scenes::Settings>(scenes::Settings{
            .directory = kDirectory,
            .accept = {},
            .opened = [this](ecs::registry&, std::string const& name) { opened.push_back(name); },
        });
    }
    ~World() { std::filesystem::remove_all(kDirectory); }

    static void write(std::string const& name, std::string const& text)
    {
        std::ofstream(std::string(kDirectory) + "/" + name + ".json", std::ios::binary) << text;
    }

    void open(std::string const& name)
    {
        scenes->open(name);
        scenes->apply(reg);
    }

    std::optional<ecs::entity> named(std::string const& name)
    {
        auto& names = reg.get_components<ecs::Name>();
        for (std::size_t const index : names.used_indices())
            if (names[index]->value == name)
                return reg.entity_from_index(index);
        return std::nullopt;
    }

    ecs::entity place(std::optional<ecs::entity> parent = std::nullopt)
    {
        ecs::entity const e = reg.create_entity(ecs::Transform{});
        reg.emplace_component<ecs::GlobalTransform>(e)._parent = parent;
        return e;
    }

    void move(std::string const& name, float x)
    {
        ecs::entity const e = *named(name);
        reg.get_components<ecs::Transform>()[e]->set_local_position({ x, 0.0f, 0.0f });
        for (auto const *info : reg.component_infos())
            if (info->name == "ecs::Transform")
                scenes->of(reg, e)->record_component(reg, e, *info);
    }
    float x_of(std::string const& name) { return reg.get_components<ecs::Transform>()[*named(name)]->get_local_position().x; }
};

void test_open()
{
    World w;
    w.open("one");
    CHECK(w.scenes->current() == "one" && w.named("One") && w.named("One's child"), "not open");
    CHECK((w.scenes->names() == std::vector<std::string>{ "broken", "one", "two" }), "%zu names", w.scenes->names().size());

    // What systems made meanwhile goes too, the player and the barrel stay.
    ecs::entity const bullet = w.place();
    ecs::entity const player = w.place();
    w.reg.emplace_component<scenes::Persistent>(player);
    ecs::entity const barrel = w.place(player);
    // Kept, but attached to and after something that goes.
    ecs::entity const hat = w.place(w.named("One"));
    w.reg.emplace_component<scenes::Persistent>(hat);
    w.reg.emplace_component<Chaser>(hat).prey = bullet;
    w.reg.emplace_component<Chaser>(player).prey = hat;

    w.scenes->open("one"); // the last one asked for is the one
    w.scenes->open("two");
    CHECK(w.scenes->has_requests() && w.scenes->current() == "one", "opened before the end of the frame");
    auto const changes = w.scenes->changes();
    w.scenes->apply(w.reg);
    CHECK(!w.scenes->has_requests() && w.scenes->current() == "two" && !w.scenes->is_open("one"), "not changed");
    CHECK(w.named("Two") && !w.named("One") && !w.named("One's child"), "the first one is still there");
    CHECK(w.reg.alive_entity_count() == 4, "%zu entities", w.reg.alive_entity_count());
    CHECK(w.reg.is_entity_valid(player) && w.reg.is_entity_valid(barrel) && w.reg.is_entity_valid(hat), "the player is gone");
    auto& globals = w.reg.get_components<ecs::GlobalTransform>();
    CHECK(globals[barrel]->_parent == player && !globals[hat]->_parent, "attached to what is gone");
    auto& chasers = w.reg.get_components<Chaser>();
    CHECK(!chasers[hat]->prey && chasers[player]->prey == hat, "pointing to what is gone");
    CHECK(w.scenes->changes() != changes, "nobody is told");
    CHECK((w.opened == std::vector<std::string>{ "one", "two" }), "told of %zu", w.opened.size());
}

void test_failure()
{
    World w;
    w.open("one");
    w.move("One", 5.0f);
    w.open("broken");
    CHECK(!w.scenes->error().empty() && w.scenes->current() == "one" && w.named("One"), "nothing left");
    w.open("nowhere");
    CHECK(!w.scenes->error().empty() && w.scenes->current() == "one", "opened what isn't");
    CHECK(w.reg.resource<ecs::SceneDraft>()->drafts.empty(), "kept for later, and still open");
    w.open("two");
    CHECK(w.scenes->error().empty(), "%s", w.scenes->error().c_str());
}

void test_add_and_remove()
{
    World w;
    w.open("one");
    w.scenes->add("two");
    w.scenes->add("two");
    w.scenes->apply(w.reg);
    CHECK(w.scenes->current() == "one" && w.scenes->is_open("two") && w.reg.alive_entity_count() == 3,
        "%zu entities", w.reg.alive_entity_count());

    // Each has its own object 1.
    CHECK(w.scenes->of(w.reg, *w.named("One")) != w.scenes->of(w.reg, *w.named("Two")), "taken for one another");
    w.move("Two", 20.0f);
    CHECK(w.scenes->modified(w.reg, "two") && !w.scenes->modified(w.reg, "one"), "the other one was changed");

    w.place(w.named("Two"));
    ecs::entity const own = w.place();
    w.scenes->remove("two");
    w.scenes->apply(w.reg);
    CHECK(!w.scenes->is_open("two") && !w.named("Two") && w.named("One") && w.named("One's child"), "not only it");
    CHECK(w.reg.is_entity_valid(own) && w.reg.alive_entity_count() == 3, "%zu entities", w.reg.alive_entity_count());
}

// In the editor: going through other scenes loses nothing, and saving
// writes them all.
void test_unsaved_changes()
{
    World w;
    w.open("one");
    w.move("One", 10.0f);
    w.open("two");
    w.move("Two", 20.0f);
    CHECK(w.scenes->modified(w.reg, "one"), "forgotten");
    w.open("one");
    CHECK(w.x_of("One") == 10.0f, "back at %f", w.x_of("One"));
    w.open("one");
    CHECK(w.x_of("One") == 10.0f, "opened over again: at %f", w.x_of("One"));

    std::string error;
    CHECK(w.scenes->save(w.reg, error), "%s", error.c_str());
    CHECK(!w.scenes->modified(w.reg, "one") && !w.scenes->modified(w.reg, "two"), "still to save");
    CHECK(read("one").find("10.0") != std::string::npos && read("two").find("20.0") != std::string::npos, "not written");
    CHECK(read("one").find("Two") == std::string::npos, "one in the other");
}

void test_create()
{
    World w;
    w.open("one");
    std::string error;
    for (char const *name : { "", "one", "../out", "a b" }) {
        error.clear();
        CHECK(!w.scenes->create(name, true, error) && !error.empty(), "created '%s'", name);
    }
    CHECK(w.scenes->create("copy", true, error) && w.scenes->create("empty", false, error), "%s", error.c_str());
    w.open("copy");
    CHECK(w.named("One") && w.scenes->current() == "copy", "not a copy");
    w.open("empty");
    CHECK(w.scenes->current() == "empty" && w.reg.alive_entity_count() == 0, "not empty");
}

void test_begin()
{
    World w;
    w.scenes->begin(w.reg, "one", "two");
    CHECK(w.scenes->current() == "one", "%s", w.scenes->current().c_str());
    w.scenes->edit("");
    w.scenes->begin(w.reg, "one", "two");
    CHECK(w.scenes->current() == "two", "%s", w.scenes->current().c_str());
    w.scenes->edit("gone");
    w.scenes->begin(w.reg, "one", "two");
    CHECK(w.scenes->current() == "one", "%s", w.scenes->current().c_str());

    // The game reloaded: its entities are gone, not what was changed.
    w.move("One", 30.0f);
    w.reg.delete_all_entities();
    w.scenes->edit("one");
    w.scenes->begin(w.reg, "two", "two");
    CHECK(w.scenes->current() == "one" && w.x_of("One") == 30.0f, "the changes are lost");
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s\nTests going from one scene to another.\nExample: ctest --test-dir build -R scenes\n", argv[0]);
        return 0;
    }
    struct Test {
        char const *name;
        void (*run)();
    };
    Test const tests[] = {
        { "opening another one", test_open },
        { "one that can't be read", test_failure },
        { "one over another", test_add_and_remove },
        { "unsaved changes", test_unsaved_changes },
        { "a new one", test_create },
        { "the first one", test_begin },
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
