// Headless tests of the scene files (ecs::Scene), on the real arena
// (scenes/arena.json) with the real component descriptions. No window, no
// plugin, no game started. Run with `./build.sh test` or ctest.
#include "Collision.hpp"
#include "Descriptions.hpp"
#include "Prop.hpp"
#include "components/Collider3D.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Name.hpp"
#include "components/NativeDescriptions.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/components3d.hpp"
#include "physics/Descriptions.hpp"
#include "scene/Scene.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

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

void register_everything(ecs::registry& reg)
{
    describe_native_components(reg);
    physics::describe_components(reg);
    bullethell::describe_components(reg);
    reg.register_component<ecs::SceneObject>();
    reg.emplace_resource<assets::AssetStore>();
}

std::string read_file(std::string const& path)
{
    std::ifstream in(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

std::optional<ecs::entity> named(ecs::registry& reg, std::string const& name)
{
    auto& names = reg.get_components<ecs::Name>();
    for (std::size_t const index : names.used_indices())
        if (names[index]->value == name)
            return ecs::entity(index);
    return std::nullopt;
}

ecs::ComponentInfo const& info_of(ecs::registry& reg, std::string const& name)
{
    for (auto const *info : reg.component_infos())
        if (info->name == name)
            return *info;
    std::printf("no component %s\n", name.c_str());
    std::abort();
}

void set_position(ecs::registry& reg, ecs::entity e, glm::vec3 position)
{
    reg.get_components<ecs::Transform>()[e]->set_local_position(position);
}

void test_arena_loads()
{
    ecs::registry reg;
    register_everything(reg);
    auto const feed = reg.resource<assets::AssetStore>()->register_asset<assets::RenderTargetAsset>(
        std::string("security-camera"), 1, 1);

    ecs::Scene scene;
    std::string error;
    CHECK(scene.load(ARENA_FILE, error), "%s", error.c_str());
    for (auto const& problem : scene.instantiate(reg))
        CHECK(false, "%s", problem.c_str());
    CHECK(reg.alive_entity_count() == scene.object_count(), "%zu entities", reg.alive_entity_count());

    // What the game's code looks for.
    auto const sun = named(reg, "Sun");
    auto const ambient = named(reg, "Ambient light");
    CHECK(sun && reg.get_components<components3d::Light>().contains(*sun), "no sun");
    CHECK(ambient && reg.get_components<components3d::Light>().contains(*ambient), "no ambient light");

    // Every loose piece can be put back.
    for (std::size_t const index : reg.get_components<bullethell::Prop>().used_indices()) {
        auto const& object = reg.get_components<ecs::SceneObject>()[index];
        CHECK(object && scene.start_transform(*object), "entity %zu has no start", index);
    }
    auto const& material = reg.get_components<components3d::Material>();
    for (std::size_t const index : material.used_indices())
        CHECK(material[index]->texture.value() != 0 && !(material[index]->texture == feed),
            "the screen's target isn't told apart by its size");
}

void test_arena_writes_back_the_same()
{
    ecs::Scene scene;
    std::string error;
    std::string const text = read_file(ARENA_FILE);
    CHECK(scene.parse(text, error), "%s", error.c_str());
    CHECK(scene.to_json() == text, "saving an untouched scene changes the file");

    // Through the components too: recording everything as loaded.
    ecs::registry reg;
    register_everything(reg);
    scene.instantiate(reg);
    for (std::size_t id = 0; id < reg.entity_id_limit(); ++id)
        for (auto const *info : reg.component_infos())
            if (info->find(reg, ecs::entity(id)))
                for (auto const& field : info->fields)
                    if (field.set)
                        scene.record_field(reg, ecs::entity(id), *info, field);
    CHECK(scene.to_json() == text, "values change on their way through the components");
}

void test_simulation_stays_out()
{
    ecs::registry reg;
    register_everything(reg);
    ecs::Scene scene;
    std::string error;
    CHECK(scene.parse(R"({ "version": 1, "entities": [ { "id": 7, "name": "Box", "components": {
        "ecs::Transform": { "position": [1, 2, 3] }, "components3d::Cuboid": {} } } ] })", error), "%s", error.c_str());
    CHECK(scene.instantiate(reg).empty(), "problems");
    auto const box = named(reg, "Box");
    CHECK(box.has_value(), "no box");
    auto const& transform = info_of(reg, "ecs::Transform");
    auto const object = *reg.get_components<ecs::SceneObject>()[*box];

    set_position(reg, *box, { 50.0f, 0.0f, 0.0f });
    CHECK(!scene.modified(), "modified by nobody");
    CHECK(scene.start_transform(object)->get_local_position() == glm::vec3(1.0f, 2.0f, 3.0f), "the start moved");

    scene.record_field(reg, *box, transform, transform.fields[0]);
    CHECK(scene.modified(), "recording went unnoticed");
    CHECK(scene.start_transform(object)->get_local_position().x == 50.0f, "position not recorded");

    // Another entity taking its id isn't part of the scene.
    reg.delete_entity(*box);
    ecs::entity const other = reg.create_entity(ecs::Transform{});
    CHECK(other == *box, "id not reused: the check below proves nothing");
    CHECK(!scene.contains(reg, other), "an entity got into the scene by its id");
    CHECK(scene.object_count() == 1, "deleting the entity changed the scene");
}

void test_editing()
{
    ecs::registry reg;
    register_everything(reg);
    ecs::Scene scene;

    ecs::entity const parent = reg.create_entity(ecs::Transform{}, ecs::Name{ "Parent" });
    ecs::entity const child = reg.create_entity(ecs::Transform{}, components3d::Sphere3D{});
    reg.emplace_component<ecs::GlobalTransform>(child)._parent = parent;
    CHECK(scene.add(reg, parent).empty(), "components left out of a described entity");
    scene.add(reg, child);
    CHECK(scene.object_count() == 2, "%zu objects", scene.object_count());

    auto const& sphere = info_of(reg, "components3d::Sphere3D");
    reg.get_components<components3d::Sphere3D>()[child]->radius = 0.3f;
    scene.record_component(reg, child, sphere);
    reg.emplace_component<ecs::Name>(child, ecs::Name{ "Child \"1\"" });
    scene.record_name(reg, child);
    CHECK(scene.to_json().find("\"radius\": 0.3,") != std::string::npos, "0.3 not written as such");

    // Into another registry, through a file.
    scene.path = (std::filesystem::temp_directory_path() / "solypengine_scene_test.json").string();
    std::string error;
    CHECK(scene.save(error), "%s", error.c_str());
    CHECK(!scene.modified(), "still modified once saved");
    ecs::registry other;
    register_everything(other);
    ecs::Scene loaded;
    CHECK(loaded.load(scene.path, error), "%s", error.c_str());
    std::filesystem::remove(scene.path);
    loaded.instantiate(other);
    auto const new_parent = named(other, "Parent");
    auto const new_child = named(other, "Child \"1\"");
    CHECK(new_parent && new_child, "names lost");
    CHECK(other.get_components<ecs::GlobalTransform>()[*new_child]->_parent == new_parent, "parent lost");
    CHECK(other.get_components<components3d::Sphere3D>()[*new_child]->radius == 0.3f, "radius lost");

    sphere.remove(reg, child);
    scene.forget_component(reg, child, sphere);
    CHECK(scene.to_json().find("Sphere3D") == std::string::npos, "component not forgotten");

    scene.remove(reg, parent);
    CHECK(scene.object_count() == 0, "the child stayed without its parent");
    CHECK(!scene.contains(reg, child) && reg.is_entity_valid(child), "removed from the scene, or deleted?");
}

void test_filter_and_unknown()
{
    ecs::registry reg;
    register_everything(reg);
    ecs::Scene scene;
    std::string error;
    CHECK(scene.parse(R"({ "version": 1, "entities": [
        { "id": 1, "components": { "bullethell::Prop": {} } },
        { "id": 2, "components": { "gone::Component": { "x": [ { "y": 1 } ] }, "components3d::Light": { "type": "Laser", "nope": 1, "range": 5 } } }
    ] })", error), "%s", error.c_str());
    auto const problems = scene.instantiate(reg, [](std::vector<std::string> const& components) {
        return std::find(components.begin(), components.end(), "bullethell::Prop") == components.end();
    });
    CHECK(reg.alive_entity_count() == 1, "the filter let %zu through", reg.alive_entity_count());
    CHECK(problems.size() == 3, "%zu problems", problems.size());
    CHECK(reg.get_components<components3d::Light>()[0]->range == 5.0f, "the good field was dropped with the bad ones");
    std::string const text = scene.to_json();
    CHECK(text.find("gone::Component") != std::string::npos && text.find("bullethell::Prop") != std::string::npos,
        "saving drops what this build skipped");
}

void test_bad_files()
{
    ecs::Scene scene;
    std::string error;
    CHECK(scene.parse(R"({ "version": 1, "entities": [ { "id": 1, "components": {} } ] })", error), "%s", error.c_str());
    char const *const bad[] = {
        "", "{", "[]", "{}", R"({ "version": 2, "entities": [] })", R"({ "version": 1, "entities": {} })",
        R"({ "version": 1, "entities": [ 3 ] })", R"({ "version": 1, "entities": [ { "components": {} } ] })",
        R"({ "version": 1, "entities": [ { "id": -1, "components": {} } ] })",
        R"({ "version": 1, "entities": [ { "id": 1 } ] })",
        R"({ "version": 1, "entities": [ { "id": 1, "components": { "a": 1 } } ] })",
        R"({ "version": 1, "entities": [ { "id": 1, "components": {} }, { "id": 1, "components": {} } ] })",
    };
    for (char const *text : bad) {
        error.clear();
        CHECK(!scene.parse(text, error) && !error.empty(), "accepted: %s", text);
    }
    CHECK(scene.object_count() == 1, "a bad file replaced the scene");
    CHECK(!scene.load("/nonexistent/scene.json", error), "loaded a file that isn't there");
    CHECK(!scene.save(error), "saved without a path");
}

}

int main()
{
    struct Test {
        char const *name;
        void (*run)();
    };
    Test const tests[] = {
        { "the arena loads", test_arena_loads },
        { "the arena writes back the same", test_arena_writes_back_the_same },
        { "the simulation stays out", test_simulation_stays_out },
        { "editing", test_editing },
        { "filter and unknown components", test_filter_and_unknown },
        { "bad files", test_bad_files },
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
