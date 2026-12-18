// Headless tests of the scene files (ecs::Scene), on the real arena
// (scenes/arena.json) with the real component descriptions. No window, no
// plugin, no game started. Run with `./build.sh test` or ctest.
#include "Avatar.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "Enemy.hpp"
#include "Health.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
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
#include "systems/PhysicsSystem3D.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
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
    // bullethell's, those of the headers above.
    ecs::detail::declarations().register_components(reg);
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
            return reg.entity_from_index(index);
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

template<typename T>
std::string readable_name()
{
    return ecs::detail::readable_type_name(typeid(T));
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
            if (info->find(reg, reg.entity_from_index(id)))
                for (auto const& field : info->fields)
                    if (field.set)
                        scene.record_field(reg, reg.entity_from_index(id), *info, field);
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
    CHECK(std::size_t(other) == std::size_t(*box), "id not reused: the check below proves nothing");
    CHECK(other != *box, "the new entity's handle equals the deleted one's");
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

// The editor's Stop: the game is reloaded, not what was being edited.
void test_draft()
{
    ecs::registry reg;
    register_everything(reg);
    reg.emplace_resource<ecs::SceneDraft>();
    std::string error;
    ecs::Scene edited;
    edited.path = "level.json";
    CHECK(!edited.resume(reg), "something to resume already");
    ecs::entity const box = reg.create_entity(ecs::Transform{}, ecs::Name{ "Box" });
    edited.add(reg, box);
    edited.keep(reg);

    ecs::Scene other;
    other.path = "other.json";
    CHECK(!other.resume(reg), "another file's scene");
    ecs::Scene scene;
    scene.path = "level.json";
    CHECK(scene.resume(reg) && scene.to_json() == edited.to_json(), "not the same scene");
    CHECK(scene.modified(), "unsaved changes taken for saved");
    CHECK(!scene.resume(reg), "resumed twice");
}

struct Pair {
    std::optional<ecs::entity> other;
};

// Two entities pointing to each other, saved and read back.
void test_entity_fields()
{
    auto const describe = [](ecs::registry& reg) {
        register_everything(reg);
        reg.describe_component<Pair>().select_entity("other", &Pair::other).allow_recursion();
    };
    ecs::registry reg;
    describe(reg);
    ecs::Scene scene;
    ecs::entity const left = reg.create_entity(Pair{}, ecs::Name{ "Left" });
    ecs::entity const right = reg.create_entity(Pair{}, ecs::Name{ "Right" });
    scene.add(reg, left);
    scene.add(reg, right);
    auto const& info = info_of(reg, readable_name<Pair>());
    reg.get_components<Pair>()[left]->other = right;
    reg.get_components<Pair>()[right]->other = left;
    scene.record_field(reg, left, info, info.fields[0]);
    scene.record_field(reg, right, info, info.fields[0]);

    ecs::registry loaded;
    describe(loaded);
    // So that entities don't have the numbers they had.
    loaded.create_entity(ecs::Transform{});
    std::string error;
    ecs::Scene copy;
    CHECK(copy.parse(scene.to_json(), error), "%s", error.c_str());
    for (auto const& problem : copy.instantiate(loaded))
        CHECK(false, "%s", problem.c_str());
    auto const l = named(loaded, "Left");
    auto const r = named(loaded, "Right");
    CHECK(l && r && loaded.get_components<Pair>()[*l]->other == *r && loaded.get_components<Pair>()[*r]->other == *l,
        "they don't point to each other anymore");

    // One of them gone: the other points to nobody, with no complaint.
    scene.remove(reg, right);
    ecs::registry alone;
    describe(alone);
    CHECK(copy.parse(scene.to_json(), error) && copy.instantiate(alone).empty(), "points to an entity that is gone");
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

void test_bodies_settle()
{
    ecs::registry reg;
    register_everything(reg);
    reg.emplace_resource<physics::PhysicsWorld3D>();
    reg.register_event<physics::Contact3DEvent>();
    reg.register_event<physics::LandedEvent>();
    reg.systems().add_system(std::make_unique<PhysicsSystem3D>());
    reg.systems().build_dependencies();

    ecs::Scene scene;
    std::string error;
    CHECK(scene.load(ARENA_FILE, error), "%s", error.c_str());
    scene.instantiate(reg);

    // One of the loose pieces, put high in the air, away from the others.
    auto& bodies = reg.get_components<physics::RigidBody3D>();
    auto& transforms = reg.get_components<ecs::Transform>();
    std::optional<ecs::entity> lifted;
    for (std::size_t const index : bodies.used_indices()) {
        CHECK(!bodies[index]->asleep, "entity %zu starts asleep: it would hang in the air", index);
        if (!lifted && reg.get_components<bullethell::Prop>().contains(index))
            lifted = reg.entity_from_index(index);
    }
    CHECK(lifted.has_value(), "nothing to lift");
    if (!lifted)
        return;
    set_position(reg, *lifted, { 700.0f, 700.0f, 150.0f });

    for (int tick = 0; tick < 60 * 10; ++tick)
        reg.run_tick(1.0f / 60.0f);
    float const height = transforms[*lifted]->get_local_position().z;
    CHECK(height < 5.0f && height > -5.0f, "still at %f", height);
    for (std::size_t const index : bodies.used_indices())
        CHECK(bodies[index]->asleep, "entity %zu never comes to rest", index);
}

// Bodies under a parent: simulated where they are seen.
void test_attached_bodies()
{
    ecs::registry reg;
    register_everything(reg);
    reg.emplace_resource<physics::PhysicsWorld3D>();
    reg.register_event<physics::Contact3DEvent>();
    reg.register_event<physics::LandedEvent>();
    reg.systems().add_system(std::make_unique<PhysicsSystem3D>());
    reg.systems().build_dependencies();

    auto const body = [&](glm::vec3 position, glm::vec3 half_extents, bool dynamic, std::optional<ecs::entity> parent) {
        ecs::entity const e = reg.create_entity();
        reg.emplace_component<ecs::Transform>(e).set_local_position(position);
        reg.emplace_component<ecs::GlobalTransform>(e, ecs::GlobalTransform{ parent, glm::mat4(1.0f) });
        reg.emplace_component<physics::Collider3D>(e, physics::Collider3D::box(half_extents));
        if (dynamic)
            reg.emplace_component<physics::RigidBody3D>(e);
        return e;
    };
    auto const world = [&](ecs::entity e) {
        glm::mat4 matrix(1.0f);
        for (std::optional<ecs::entity> at = e; at; at = reg.get_components<ecs::GlobalTransform>()[*at]->_parent)
            matrix = reg.get_components<ecs::Transform>()[*at]->get_local_matrix() * matrix;
        return glm::vec3(matrix[3]);
    };
    body({ 0.0f, 0.0f, -10.0f }, { 500.0f, 500.0f, 10.0f }, false, std::nullopt);

    // A shelf under a turned, raised entity: at (-100, 0, 50) in the world.
    ecs::entity const pivot = reg.create_entity();
    auto& turned = reg.emplace_component<ecs::Transform>(pivot);
    turned.set_local_position({ 0.0f, 0.0f, 50.0f });
    turned.set_local_rotation(glm::angleAxis(glm::radians(90.0f), glm::vec3{ 0.0f, 0.0f, 1.0f }));
    reg.emplace_component<ecs::GlobalTransform>(pivot);
    body({ 0.0f, 100.0f, 0.0f }, { 20.0f, 20.0f, 5.0f }, false, pivot);
    ecs::entity const dropped = body({ -100.0f, 0.0f, 90.0f }, { 5.0f, 5.0f, 5.0f }, true, std::nullopt);

    // Two crates, one under the other: each falls on its own.
    ecs::entity const first = body({ 100.0f, 0.0f, 40.0f }, { 10.0f, 10.0f, 10.0f }, true, std::nullopt);
    ecs::entity const second = body({ 60.0f, 0.0f, 60.0f }, { 10.0f, 10.0f, 10.0f }, true, first);

    // A crate with a part of it sticking in and out.
    ecs::entity const carrier = body({ 0.0f, 200.0f, 60.0f }, { 10.0f, 10.0f, 10.0f }, true, std::nullopt);
    ecs::entity const part = body({ 12.0f, 0.0f, 5.0f }, { 5.0f, 5.0f, 5.0f }, false, carrier);

    for (int tick = 0; tick < 60 * 4; ++tick)
        reg.run_tick(1.0f / 60.0f);

    auto const close = [](glm::vec3 a, glm::vec3 b) { return glm::length(a - b) < 1.5f; };
    glm::vec3 at = world(dropped);
    CHECK(close(at, { -100.0f, 0.0f, 60.0f }), "through the shelf: %f %f %f", at.x, at.y, at.z);
    at = world(first);
    CHECK(close(at, { 100.0f, 0.0f, 10.0f }), "the parent crate at %f %f %f", at.x, at.y, at.z);
    at = world(second);
    CHECK(close(at, { 160.0f, 0.0f, 10.0f }), "the child crate at %f %f %f", at.x, at.y, at.z);
    at = world(carrier);
    CHECK(close(at, { 0.0f, 200.0f, 10.0f }), "pushed by its own part: %f %f %f", at.x, at.y, at.z);
    at = world(part);
    CHECK(close(at, { 12.0f, 200.0f, 15.0f }), "the part isn't carried: %f %f %f", at.x, at.y, at.z);
    for (ecs::entity const e : { dropped, first, second, carrier })
        CHECK(reg.get_components<physics::RigidBody3D>()[e]->asleep, "#%zu never rests", static_cast<std::size_t>(e));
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
        { "kept across a reload", test_draft },
        { "entities pointing to each other", test_entity_fields },
        { "filter and unknown components", test_filter_and_unknown },
        { "bodies settle by themselves", test_bodies_settle },
        { "bodies under a parent", test_attached_bodies },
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
