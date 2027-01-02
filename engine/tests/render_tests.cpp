// Headless tests of the renderers' shared, window-free parts: what hides
// what (renderer::SceneOccluders and collect_occluders), the camera's
// frustum (renderer::Frustum), the order the 2D is drawn in and the size a
// text is thought to have. No ECS registry: collect_occluders gets a
// stand-in for the render system's accessor. Run with `./build.sh test`,
// `ctest --test-dir build` or ./build/engine/render_tests.
#include "graphics/DrawOrder.hpp"
#include "graphics/Frustum.hpp"
#include "graphics/HiddenBoxes.hpp"
#include "graphics/ParticleEffects.hpp"
#include "graphics/ParticleMotion.hpp"
#include "graphics/RenderScale.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/TextMetrics.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <random>
#include <tuple>
#include <utility>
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

ecs::GlobalTransform placed_at(glm::vec3 at, float yaw_degrees = 0.0f)
{
    ecs::GlobalTransform global{};
    global.matrix = glm::rotate(glm::mat4(1.0f), glm::radians(yaw_degrees), glm::vec3(0.0f, 0.0f, 1.0f));
    global.matrix[3] = glm::vec4(at, 1.0f);
    return global;
}

// The part of a render system's accessor collect_occluders uses:
// query<T>() (entity, component pairs) and get<T>(entity) (empty when
// the entity has none).
struct FakeAccessor {
    template <typename T>
    using Table = std::map<std::size_t, std::optional<T>>;

    std::tuple<Table<ecs::GlobalTransform>, Table<components2d::Visibility>, Table<components3d::NotOccluding>,
        Table<components3d::Cuboid>, Table<components3d::CuboidChunk>, Table<components3d::Sphere3D>, Table<components3d::Plane>,
        Table<components3d::MeshRenderer>> tables;

    template <typename T>
    Table<T>& table() { return std::get<Table<T>>(tables); }

    template <typename T>
    std::optional<T>& get(ecs::entity entity)
    {
        return table<T>()[static_cast<std::size_t>(entity)];
    }

    template <typename T>
    std::vector<std::pair<ecs::entity, T>> query()
    {
        std::vector<std::pair<ecs::entity, T>> out;
        for (auto& [id, component] : table<T>())
            if (component)
                out.emplace_back(ecs::entity(id, 0), *component);
        return out;
    }
};

// Same scene, rays walked linearly (no index) and through the grid: same
// answers, distance and entity.
void test_grid_matches_linear()
{
    std::mt19937 rng(1234);
    std::uniform_real_distribution<float> spread(-400.0f, 400.0f);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    for (int scene_index = 0; scene_index < 6; ++scene_index) {
        renderer::SceneOccluders linear;
        std::size_t entity = 1;
        for (int i = 0; i < 300; ++i) {
            components3d::Cuboid box;
            // Mostly small, a few walls far longer than the grid's cells.
            float const length = i % 37 == 0 ? 600.0f : 4.0f + unit(rng) * 40.0f;
            box.size = { length, 5.0f + unit(rng) * 60.0f, 4.0f + unit(rng) * 30.0f };
            ecs::GlobalTransform const at = placed_at({ spread(rng), spread(rng), unit(rng) * 20.0f }, unit(rng) * 360.0f);
            linear.boxes.push_back({ entity++, glm::inverse(renderer::cuboid_render_matrix(at, box)) });
        }
        for (int i = 0; i < 80; ++i)
            linear.balls.push_back({ entity++, renderer::swap_yz({ spread(rng), spread(rng), unit(rng) * 50.0f }),
                2.0f + unit(rng) * 20.0f });
        linear.floors.push_back({ entity++, 0.0f, { 0.0f, 0.0f }, { 0.0f, 0.0f }, true });

        renderer::SceneOccluders grid = linear;
        grid.build_index(scene_index % 2 == 0 ? renderer::SceneOccluders::kCellSize : 7.0f);
        CHECK(grid.indexed() && !linear.indexed(), "scene %d: index state", scene_index);

        int mismatches = 0;
        int hits = 0;
        for (int ray = 0; ray < 2000; ++ray) {
            glm::vec3 const origin{ spread(rng) * 1.3f, spread(rng) * 1.3f, 1.0f + unit(rng) * 120.0f };
            glm::vec3 direction{ unit(rng) - 0.5f, unit(rng) - 0.5f, (unit(rng) - 0.7f) * (ray % 5 == 0 ? 0.0f : 0.6f) };
            if (ray % 97 == 0)
                direction = { 0.0f, 0.0f, -1.0f }; // straight down
            direction = glm::normalize(direction);
            float const reach = ray % 3 == 0 ? 1e30f : 50.0f + unit(rng) * 900.0f;
            std::size_t const ignored = 1 + static_cast<std::size_t>(unit(rng) * 300.0f);

            auto const a = linear.raycast(origin, direction, reach, { ignored });
            auto const b = grid.raycast(origin, direction, reach, { ignored });
            if (a)
                ++hits;
            // Starting inside two overlapping boxes, both are hit at 0:
            // either answer is right.
            bool const same = a.has_value() == b.has_value()
                && (!a || (std::abs(a->distance - b->distance) < 1e-3f && (a->entity == b->entity || a->distance < 1e-3f)));
            if (!same && ++mismatches <= 3)
                std::printf("    ray %d: linear %s %f #%zu, grid %s %f #%zu\n", ray, a ? "hit" : "miss",
                    a ? a->distance : 0.0f, a ? a->entity : 0, b ? "hit" : "miss", b ? b->distance : 0.0f,
                    b ? b->entity : 0);
        }
        CHECK(mismatches == 0, "scene %d: %d rays out of 2000 differ", scene_index, mismatches);
        CHECK(hits > 200, "scene %d: only %d hits, the scene tests little", scene_index, hits);
    }
}

// Added to after build_index: walked linearly again, nothing missed.
void test_stale_index_falls_back()
{
    renderer::SceneOccluders scene;
    components3d::Cuboid box;
    box.size = { 10.0f, 10.0f, 10.0f };
    scene.boxes.push_back({ 1, glm::inverse(renderer::cuboid_render_matrix(placed_at({ 100.0f, 0.0f, 0.0f }), box)) });
    scene.build_index();
    CHECK(scene.indexed(), "not indexed");
    scene.boxes.push_back({ 2, glm::inverse(renderer::cuboid_render_matrix(placed_at({ 50.0f, 0.0f, 0.0f }), box)) });
    CHECK(!scene.indexed(), "a stale index is still used");
    auto hit = scene.raycast({ 0.0f, 0.0f, 5.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->entity == 2 && std::abs(hit->distance - 45.0f) < 1e-3f, "hit %zu at %f",
        hit ? hit->entity : 0, hit ? hit->distance : -1.0f);
}

// collect_occluders with a cache: what didn't move isn't recomputed, what
// moved is, what's gone is gone, and the result is the same as without.
void test_collect_with_cache()
{
    FakeAccessor scene;
    for (std::size_t e = 1; e <= 50; ++e) {
        scene.get<ecs::GlobalTransform>(ecs::entity(e, 0)) = placed_at({ static_cast<float>(e) * 20.0f, 0.0f, 0.0f });
        components3d::Cuboid box;
        box.size = { 10.0f, 10.0f, 10.0f };
        scene.get<components3d::Cuboid>(ecs::entity(e, 0)) = box;
    }
    // A mesh, its model 4 x 4 x 4 around its origin.
    scene.get<ecs::GlobalTransform>(ecs::entity(60, 0)) = placed_at({ 0.0f, 100.0f, 0.0f });
    components3d::MeshRenderer mesh;
    mesh.model = renderer::AssetId(3);
    scene.get<components3d::MeshRenderer>(ecs::entity(60, 0)) = mesh;
    // Hidden and see-through ones don't count.
    scene.get<components2d::Visibility>(ecs::entity(5, 0)) = components2d::Visibility{ false };
    scene.get<components3d::NotOccluding>(ecs::entity(6, 0)) = components3d::NotOccluding{};

    int bounds_asked = 0;
    auto model_bounds = [&bounds_asked](renderer::AssetId model, glm::vec3& low, glm::vec3& high) {
        ++bounds_asked;
        if (model.value() != 3)
            return false;
        low = glm::vec3(-2.0f);
        high = glm::vec3(2.0f);
        return true;
    };

    renderer::OccluderCache cache;
    renderer::SceneOccluders first;
    renderer::collect_occluders(scene, first, model_bounds, &cache);
    CHECK(first.boxes.size() == 49 && cache.recomputed == 49, "first frame: %zu boxes, %zu computed",
        first.boxes.size(), cache.recomputed);
    CHECK(first.indexed(), "collect didn't index");

    // Nothing moved: nothing recomputed, the model's bounds not asked.
    bounds_asked = 0;
    renderer::SceneOccluders second;
    renderer::collect_occluders(scene, second, model_bounds, &cache);
    CHECK(cache.recomputed == 0 && bounds_asked == 0, "still frame: %zu computed, bounds asked %d",
        cache.recomputed, bounds_asked);
    CHECK(second.boxes.size() == 49, "%zu boxes", second.boxes.size());

    // One box moves, one grows, one goes away.
    scene.get<ecs::GlobalTransform>(ecs::entity(10, 0)) = placed_at({ 200.0f, 300.0f, 0.0f });
    scene.get<components3d::Cuboid>(ecs::entity(11, 0))->size.x = 30.0f;
    scene.get<components3d::Cuboid>(ecs::entity(12, 0)).reset();
    renderer::SceneOccluders third;
    renderer::collect_occluders(scene, third, model_bounds, &cache);
    CHECK(cache.recomputed == 2 && third.boxes.size() == 48, "moving frame: %zu computed, %zu boxes",
        cache.recomputed, third.boxes.size());

    // Same as computed from scratch, ray for ray.
    renderer::SceneOccluders scratch;
    renderer::collect_occluders(scene, scratch, model_bounds);
    int differ = 0;
    for (int i = 0; i < 200; ++i) {
        glm::vec3 const origin{ static_cast<float>(i) * 6.0f - 100.0f, -50.0f, 5.0f };
        glm::vec3 const direction = glm::normalize(glm::vec3{ 0.1f * static_cast<float>(i % 7) - 0.3f, 1.0f, 0.0f });
        auto const a = third.raycast(origin, direction, 2000.0f);
        auto const b = scratch.raycast(origin, direction, 2000.0f);
        if (a.has_value() != b.has_value() || (a && (a->entity != b->entity || std::abs(a->distance - b->distance) > 1e-3f)))
            ++differ;
    }
    CHECK(differ == 0, "%d rays differ from a fresh collect", differ);

    // The moved box is where it went, the mesh where it stands.
    auto hit = third.raycast({ 200.0f, 0.0f, 5.0f }, { 0.0f, 1.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->entity == 10 && std::abs(hit->distance - 295.0f) < 1e-2f, "moved box: %zu at %f",
        hit ? hit->entity : 0, hit ? hit->distance : -1.0f);
    hit = third.raycast({ -50.0f, 100.0f, 1.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->entity == 60 && std::abs(hit->distance - 48.0f) < 1e-2f, "mesh: %zu at %f",
        hit ? hit->entity : 0, hit ? hit->distance : -1.0f);

    // Handing it over by swap leaves a usable object behind.
    std::swap(first, third);
    CHECK(first.indexed() && first.boxes.size() == 48, "swapped-in scene lost its index");
}

renderer::CameraView looking_down_x()
{
    renderer::CameraView view;
    view.active = true;
    view.eye = { 0.0f, 10.0f, 0.0f };
    view.target = { 1.0f, 10.0f, 0.0f };
    view.forward = { 1.0f, 0.0f, 0.0f };
    view.right = glm::normalize(glm::cross(view.forward, glm::vec3{ 0.0f, 1.0f, 0.0f }));
    view.up = glm::cross(view.right, view.forward);
    view.fov = 60.0f;
    view.near_plane = 0.5f;
    view.far_plane = 500.0f;
    view.width = 800.0f;
    view.height = 600.0f;
    return view;
}

void test_draw_order()
{
    using Kind = renderer::Drawn2D::Kind;
    std::vector<renderer::Drawn2D> drawn{
        { 1, Kind::Sprite, ecs::entity(0, 0) }, { 0, Kind::Text, ecs::entity(1, 0) }, { 0, Kind::Rect, ecs::entity(2, 0) },
        { 0, Kind::Rect, ecs::entity(3, 0) }, { -1, Kind::Text, ecs::entity(4, 0) }, { 1, Kind::Rect, ecs::entity(5, 0) },
    };
    renderer::sort_2d(drawn);
    std::size_t const expected[] = { 4, 2, 3, 1, 0, 5 };
    for (std::size_t i = 0; i < drawn.size(); ++i)
        CHECK(drawn[i].entity == ecs::entity(expected[i], 0), "%zu: not #%zu", i, expected[i]);
}

void test_text_estimate()
{
    components2d::Text text;
    text.size = 20.0f;
    text.content = "\xc3\xa9t\xc3\xa9\nlonger"; // two accents, two bytes each
    CHECK(renderer::estimate_text(text) == glm::vec2(60.0f, 40.0f), "%g x %g",
        static_cast<double>(renderer::estimate_text(text).x), static_cast<double>(renderer::estimate_text(text).y));
}

// A CuboidChunk: its boxes are occluders of its entity, kept in the cache
// until the chunk moves or gets another box, and its render bounds hold
// every box.
void test_cuboid_chunk()
{
    FakeAccessor scene;
    ecs::entity const id(3, 0);
    components3d::CuboidChunk chunk;
    chunk.add({ { 0.0f, 0.0f, 0.0f }, { 10.0f, 20.0f, 10.0f } });
    chunk.add({ { 100.0f, 0.0f, 0.0f }, { 10.0f, 20.0f, 30.0f } });
    scene.get<ecs::GlobalTransform>(id) = placed_at({ 0.0f, 0.0f, 0.0f });
    scene.get<components3d::CuboidChunk>(id) = chunk;
    auto no_models = [](renderer::AssetId, glm::vec3&, glm::vec3&) { return false; };
    renderer::OccluderCache cache;

    renderer::SceneOccluders first;
    renderer::collect_occluders(scene, first, no_models, &cache);
    CHECK(first.boxes.size() == 2 && cache.recomputed == 2, "%zu boxes, %zu computed", first.boxes.size(), cache.recomputed);
    auto hit = first.raycast({ -50.0f, 0.0f, 10.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f);
    CHECK(hit && hit->entity == 3 && std::abs(hit->distance - 45.0f) < 1e-3f, "hit %zu at %f",
        hit ? hit->entity : 0, hit ? hit->distance : -1.0f);
    CHECK(!first.raycast({ -50.0f, 0.0f, 25.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f), "hit over the boxes");

    renderer::SceneOccluders second;
    renderer::collect_occluders(scene, second, no_models, &cache);
    CHECK(second.boxes.size() == 2 && cache.recomputed == 0, "still chunk: %zu computed", cache.recomputed);

    scene.get<components3d::CuboidChunk>(id)->add({ { 200.0f, 0.0f, 0.0f }, { 10.0f, 20.0f, 10.0f } });
    renderer::SceneOccluders third;
    renderer::collect_occluders(scene, third, no_models, &cache);
    CHECK(third.boxes.size() == 3 && cache.recomputed == 3, "new box: %zu boxes, %zu computed",
        third.boxes.size(), cache.recomputed);

    scene.get<ecs::GlobalTransform>(id) = placed_at({ 0.0f, 500.0f, 0.0f }, 30.0f);
    renderer::SceneOccluders fourth;
    renderer::collect_occluders(scene, fourth, no_models, &cache);
    CHECK(cache.recomputed == 3, "moved chunk: %zu computed", cache.recomputed);
    CHECK(!fourth.raycast({ -50.0f, 0.0f, 10.0f }, { 1.0f, 0.0f, 0.0f }, 1000.0f), "hit where the chunk was");

    // A box turned a quarter around y: it lies along x, from its position.
    components3d::CuboidChunk::Box lying{ .position = { 300.0f, 0.0f, 50.0f }, .size = { 2.0f, 80.0f, 2.0f } };
    lying.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 const tip(renderer::chunk_box_render_matrix(glm::mat4(1.0f), lying) * glm::vec4(0.0f, 0.5f, 0.0f, 1.0f));
    CHECK(glm::distance(tip, glm::vec3(380.0f, 50.0f, 0.0f)) < 0.01f, "its end at %.1f %.1f %.1f", tip.x, tip.y, tip.z);
    scene.get<components3d::CuboidChunk>(id)->add(lying);

    // The bounds hold the 8 corners of every box, moved and turned.
    ecs::GlobalTransform const& global = *scene.get<ecs::GlobalTransform>(id);
    components3d::CuboidChunk const& moved = *scene.get<components3d::CuboidChunk>(id);
    renderer::RenderSphere const bounds = renderer::chunk_render_bounds(global, moved);
    glm::mat4 const placement = renderer::entity_render_matrix(global);
    float worst = 0.0f;
    for (components3d::CuboidChunk::Box const& box : moved.boxes()) {
        glm::mat4 const unit = renderer::chunk_box_render_matrix(placement, box);
        for (float const x : { -0.5f, 0.5f })
            for (float const y : { -0.5f, 0.5f })
                for (float const z : { -0.5f, 0.5f })
                    worst = std::max(worst, glm::length(glm::vec3(unit * glm::vec4(x, y, z, 1.0f)) - bounds.center) - bounds.radius);
    }
    CHECK(worst <= 1e-2f, "a corner %f past the bounds", worst);

    scene.get<components2d::Visibility>(id) = components2d::Visibility{ false };
    renderer::SceneOccluders hidden;
    renderer::collect_occluders(scene, hidden, no_models, &cache);
    CHECK(hidden.boxes.empty(), "a hidden chunk hides things");
}

void test_frustum()
{
    renderer::Frustum const frustum(looking_down_x());
    // Render space: in front, behind, past the far plane, off to a side.
    CHECK(frustum.sees_sphere({ 100.0f, 10.0f, 0.0f }, 1.0f), "in front not seen");
    CHECK(!frustum.sees_sphere({ -100.0f, 10.0f, 0.0f }, 1.0f), "behind seen");
    CHECK(!frustum.sees_sphere({ 600.0f, 10.0f, 0.0f }, 1.0f), "past the far plane seen");
    CHECK(!frustum.sees_sphere({ 100.0f, 10.0f, 300.0f }, 1.0f), "far to the side seen");
    // Straddling a side plane: still seen.
    CHECK(frustum.sees_sphere({ 100.0f, 10.0f, 80.0f }, 30.0f), "straddling not seen");
    // The vertical extent is 60 degrees: tan(30) * 100 = 57.7 up.
    CHECK(frustum.sees_sphere({ 100.0f, 10.0f + 55.0f, 0.0f }, 1.0f), "just inside the top not seen");
    CHECK(!frustum.sees_sphere({ 100.0f, 10.0f + 62.0f, 0.0f }, 1.0f), "just over the top seen");
    // The horizontal one is wider (4:3): 57.7 * 4/3 = 77 to the side.
    CHECK(frustum.sees_sphere({ 100.0f, 10.0f, 74.0f }, 1.0f), "just inside the side not seen");
    CHECK(!frustum.sees_sphere({ 100.0f, 10.0f, 80.0f }, 1.0f), "just past the side seen");
    // An inactive view sees everything (nothing is culled).
    renderer::Frustum const none{ renderer::CameraView{} };
    CHECK(none.sees_sphere({ -1e4f, 0.0f, 0.0f }, 1.0f), "an inactive view culls");
}

// What it says is hidden is, by rays to points all over it; and it does see that
// what is behind a wall is hidden.
void test_hidden_boxes()
{
    std::mt19937 rng(11);
    auto between = [&rng](float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng); };
    auto box_at = [](glm::vec3 middle, glm::vec3 size) { return glm::scale(glm::translate(glm::mat4(1.0f), middle), size); };
    int hidden = 0;
    int seen = 0;
    int wrong = 0;
    for (int scene = 0; scene < 120; ++scene) {
        bool const sun = scene % 3 == 0;
        glm::vec3 const eye = sun ? glm::vec3(300.0f, 700.0f, 200.0f) : glm::vec3(0.0f, 50.0f, 0.0f);
        glm::mat4 const look = glm::lookAt(eye, sun ? glm::vec3(0.0f) : glm::vec3(between(-60, 60), between(20, 80), -100.0f), glm::vec3(0, 1, 0));
        glm::mat4 const clip = (sun ? glm::ortho(-500.0f, 500.0f, -500.0f, 500.0f, 1.0f, 1600.0f)
            : glm::perspective(glm::radians(70.0f), 16.0f / 9.0f, 2.0f, 3000.0f)) * look;
        renderer::HiddenBoxes boxes;
        boxes.begin(clip, 256, sun ? 256 : 144);
        renderer::SceneOccluders rays;
        for (int i = 0; i < 12; ++i) {
            // Walls, some of them beside the eye and past it; a third turned.
            glm::vec3 const size = i % 2 ? glm::vec3(between(80, 500), between(80, 300), 12.0f) : glm::vec3(12.0f, between(80, 300), between(80, 500));
            glm::vec3 middle(between(-300, 300), between(0, 120), between(-400, 100));
            if (!sun && std::abs(middle.x) < size.x * 0.5f + 5.0f && std::abs(middle.z) < size.z * 0.5f + 5.0f)
                middle.z = -size.z - 40.0f;
            glm::mat4 box = box_at(middle, size);
            if (i % 3 == 0 && (sun || glm::length(middle) > glm::length(size)))
                box = glm::translate(glm::mat4(1.0f), middle) * glm::rotate(glm::mat4(1.0f), between(0, 3), glm::normalize(glm::vec3(0.3f, 1, 0.2f)))
                    * glm::scale(glm::mat4(1.0f), size);
            boxes.add(box);
            rays.boxes.push_back({ static_cast<std::size_t>(i), glm::inverse(box) });
        }
        for (int i = 0; i < 60; ++i) {
            glm::vec3 const middle(between(-450, 450), between(0, 200), between(-600, 0));
            glm::vec3 const size(between(5, 60), between(5, 60), between(5, 60));
            if (!boxes.hides(box_at(middle, size))) {
                ++seen;
                continue;
            }
            ++hidden;
            for (int k = 0; k < 40; ++k) {
                glm::vec3 const point = middle + size * glm::vec3(between(-0.5f, 0.5f), between(-0.5f, 0.5f), between(-0.5f, 0.5f));
                glm::vec4 const at = clip * glm::vec4(point, 1.0f);
                if (std::abs(at.x) > at.w || std::abs(at.y) > at.w || std::abs(at.z) > at.w)
                    continue;
                // The sun's rays leave from its near plane.
                glm::vec3 const toward = sun ? glm::normalize(eye) : glm::normalize(eye - point);
                float const far = sun ? glm::dot(eye - point, toward) - 1.0f : glm::length(eye - point) - 2.0f;
                if (!rays.raycast(renderer::swap_yz(point), renderer::swap_yz(toward), far))
                    ++wrong;
            }
        }
    }
    CHECK(wrong == 0, "%d points in sight of boxes said hidden", wrong);
    CHECK(hidden > 1000 && seen > 1000, "%d hidden, %d seen", hidden, seen);

    renderer::HiddenBoxes room;
    room.begin(glm::perspective(glm::radians(70.0f), 16.0f / 9.0f, 2.0f, 3000.0f), 256, 144);
    glm::mat4 const behind = box_at({ 0.0f, 0.0f, -400.0f }, glm::vec3(50.0f));
    CHECK(!room.hides(behind), "hidden by nothing");
    // A door in a wall.
    room.add(box_at({ -260.0f, 0.0f, -200.0f }, { 500.0f, 600.0f, 10.0f }));
    room.add(box_at({ 260.0f, 0.0f, -200.0f }, { 500.0f, 600.0f, 10.0f }));
    CHECK(!room.hides(behind), "hidden by a wall with a door");
    CHECK(room.hides(box_at({ 200.0f, 0.0f, -400.0f }, glm::vec3(50.0f))), "seen through the wall");
    room.add(box_at({ 0.0f, 0.0f, -200.0f }, { 20.0f, 600.0f, 10.0f }));
    CHECK(room.hides(behind), "seen through the closed door");
    CHECK(!room.hides(box_at({ 0.0f, 0.0f, -100.0f }, glm::vec3(50.0f))), "in front of the wall, hidden");
}

void test_particles()
{
    using components3d::Particles;
    auto const alive = [](Particles const& of, float floor = -1e9f) {
        int there = 0;
        for (std::uint32_t i = 0; i < of.count; ++i)
            there += renderer::particle_of(of, i, floor).has_value();
        return there;
    };
    Particles burst{ .count = 200, .life = { 0.5f, 1.0f }, .box = { 5.0f, 5.0f, 5.0f }, .spread = 0.25f, .speed = { 50.0f, 100.0f }, .drag = 2.0f, .gravity = 300.0f, .size = { 2.0f, 4.0f }, .grows = 3.0f };
    CHECK(alive(burst) == 200 && !renderer::particles_over(burst), "not all there at once");
    burst.age = 0.75f;
    int const half = alive(burst);
    CHECK(half > 60 && half < 140, "%d of 200 halfway", half);
    burst.age = 1.0f;
    CHECK(alive(burst) == 0 && renderer::particles_over(burst), "some stay");

    // The same each time, and never farther than it says; another seed, others.
    Particles other = burst;
    other.seed = 2;
    int same = 0;
    for (float const age : { 0.0f, 0.1f, 0.3f, 0.49f }) {
        burst.age = other.age = age;
        for (std::uint32_t i = 0; i < burst.count; ++i) {
            auto const one = renderer::particle_of(burst, i), again = renderer::particle_of(burst, i), elsewhere = renderer::particle_of(other, i);
            CHECK(one && again && elsewhere && one->at == again->at, "not the same twice");
            if (!one || !elsewhere)
                continue;
            same += glm::distance(one->at, elsewhere->at) < 1e-4f;
            CHECK(glm::length(one->at) + one->size * 0.5f <= renderer::particles_reach(burst), "farther than its reach");
            CHECK(one->size >= 2.0f && one->size <= 12.0f && one->color.a <= 1.0f && one->color.a >= 0.0f, "size %.2f", static_cast<double>(one->size));
        }
    }
    CHECK(same == 0, "%d the same with another seed", same);

    // Within the spread, over the floor, and a line has a length.
    Particles jet{ .count = 100, .life = { 1.0f, 1.0f }, .direction = { 1.0f, 0.0f, 0.0f }, .spread = 0.0f, .speed = { 100.0f, 100.0f }, .stretch = 0.1f };
    jet.age = 0.5f;
    for (std::uint32_t i = 0; i < jet.count; ++i)
        if (auto const one = renderer::particle_of(jet, i))
            CHECK(glm::distance(one->at, { 50.0f, 0.0f, 0.0f }) < 1e-2f && glm::distance(one->tail, { 40.0f, 0.0f, 0.0f }) < 1e-2f, "not straight ahead");
    jet.gravity = 1000.0f;
    for (std::uint32_t i = 0; i < jet.count; ++i)
        if (auto const one = renderer::particle_of(jet, i, -20.0f))
            CHECK(one->at.z == -20.0f, "through the floor: %.1f", static_cast<double>(one->at.z));

    // Without end: once they all began, as many as ever, and not where they were.
    Particles smoke{ .count = 50, .life = { 1.0f, 1.0f }, .over = 1.0f, .looping = true };
    CHECK(alive(smoke) < 5, "all at once");
    smoke.age = 1.5f;
    int const now = alive(smoke);
    auto const before = renderer::particle_of(smoke, 0);
    smoke.age = 501.5f;
    auto const after = renderer::particle_of(smoke, 0);
    CHECK(now >= 49 && alive(smoke) >= 48 && !renderer::particles_over(smoke), "%d then %d of 50", now, alive(smoke));
    CHECK(before && after && glm::distance(before->at, after->at) > 1.0f, "the same again");

    // A third color on the way, the wind, and the pictures one after the other.
    Particles more{ .count = 1, .life = { 1.0f, 1.0f }, .speed = { 0.0f, 0.0f }, .wind = { 10.0f, 0.0f, 0.0f }, .from = { 1.0f, 0.0f, 0.0f, 1.0f }, .to = { 0.0f, 0.0f, 1.0f, 0.0f },
        .middle = { 0.0f, 1.0f, 0.0f, 0.5f }, .middle_at = 0.5f };
    more.age = 0.5f;
    auto const halfway = renderer::particle_of(more, 0);
    CHECK(halfway && glm::distance(halfway->color, { 0.0f, 1.0f, 0.0f, 0.5f }) < 1e-4f && glm::distance(halfway->at, { 5.0f, 0.0f, 0.0f }) < 1e-3f, "no color on the way, or no wind");
    more.middle_at = 0.0f;
    auto const plain = renderer::particle_of(more, 0);
    CHECK(plain && plain->color.g == 0.0f, "a color on the way without one");
    more.frames = { 4.0f, 2.0f };
    CHECK(renderer::particle_frame(more, 0.0f) == glm::vec4(0.0f, 0.0f, 0.25f, 0.5f) && renderer::particle_frame(more, 0.99f) == glm::vec4(0.75f, 0.5f, 0.25f, 0.5f)
        && renderer::particle_frame(more, 1.0f) == glm::vec4(0.75f, 0.5f, 0.25f, 0.5f), "not the right picture");
    CHECK(renderer::particle_frame(jet, 0.7f) == glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), "not the whole picture");

    // Those ready to use: seen at once or soon, within their reach, and over in the end but for two.
    for (Particles one : { particles::sparks(), particles::smoke(), particles::dust(), particles::debris(), particles::blast(), particles::fire(), particles::rain() }) {
        one.age = one.looping ? 5.0f : 0.05f;
        CHECK(alive(one) > one.count / 2, "%d of %d", alive(one), one.count);
        for (std::uint32_t i = 0; i < one.count; ++i)
            if (auto const it = renderer::particle_of(one, i))
                CHECK(glm::length(it->at) <= renderer::particles_reach(one), "out of reach");
        one.age = 100.0f;
        CHECK(renderer::particles_over(one) != one.looping, "never over, or too soon");
    }

    Particles const none{ .count = 0 };
    CHECK(alive(none) == 0, "some of none");
}

// A card for which a frame takes `fixed` ms, and `pixels` more for the whole screen.
void test_render_scale()
{
    struct Seen {
        float last;
        int changes; // over the last ten seconds
    };
    auto const play = [](renderer::RenderScale& scale, float fixed, float pixels, float seconds = 40.0f) {
        Seen seen{ scale.now(), 0 };
        for (float t = 0.0f; t < seconds;) {
            float const took = fixed + pixels * seen.last * seen.last, frame = std::max(took, 1000.0f / 60.0f) / 1000.0f;
            float const now = scale.follow(took, frame, 60.0f);
            seen.changes += now != seen.last && t > seconds - 10.0f;
            seen.last = now;
            t += frame;
        }
        return seen;
    };
    renderer::RenderScale scale;
    Seen seen = play(scale, 2.0f, 8.0f);
    CHECK(seen.last == 1.0f, "smaller for nothing: %.1f", static_cast<double>(seen.last));
    seen = play(scale, 4.0f, 20.0f);
    CHECK(seen.last == 0.7f && seen.changes == 0, "%.1f, %d changes", static_cast<double>(seen.last), seen.changes);
    // Hopeless: as small as it goes, and no less.
    seen = play(scale, 20.0f, 20.0f);
    CHECK(seen.last == 0.5f && seen.changes == 0, "%.1f, %d changes", static_cast<double>(seen.last), seen.changes);
    seen = play(scale, 2.0f, 8.0f);
    CHECK(seen.last == 1.0f && seen.changes == 0, "not back: %.1f", static_cast<double>(seen.last));
    // One slow frame now and then changes nothing.
    for (int i = 0; i < 2000; ++i)
        scale.follow(i % 100 == 0 ? 60.0f : 8.0f, 1.0f / 60.0f, 60.0f);
    CHECK(scale.now() == 1.0f, "for one frame: %.1f", static_cast<double>(scale.now()));
    // Wherever the limit is, it settles.
    for (float pixels = 5.0f; pixels < 60.0f; pixels += 1.0f) {
        renderer::RenderScale other;
        seen = play(other, 3.0f, pixels);
        CHECK(seen.changes <= 2, "%.0f ms: %d changes", static_cast<double>(pixels), seen.changes);
    }
    // Mostly what doesn't depend on its size: 0.7 would do, and it stops next to it.
    renderer::RenderScale mixed;
    play(mixed, 4.0f, 30.0f, 5.0f);
    seen = play(mixed, 10.0f, 8.0f);
    CHECK(seen.last >= 0.6f, "too small: %.1f", static_cast<double>(seen.last));
    // Not under what it is told.
    for (int i = 0; i < 2000; ++i)
        mixed.follow(40.0f, 1.0f / 30.0f, 60.0f, 0.65f);
    CHECK(mixed.now() == 0.7f, "under the least: %.1f", static_cast<double>(mixed.now()));
}

}

int main()
{
    struct Test {
        char const* name;
        void (*run)();
    };
    Test const tests[] = {
        { "grid raycast matches linear", test_grid_matches_linear },
        { "stale index falls back", test_stale_index_falls_back },
        { "collect with cache", test_collect_with_cache },
        { "cuboid chunk", test_cuboid_chunk },
        { "frustum", test_frustum },
        { "hidden boxes", test_hidden_boxes },
        { "particles", test_particles },
        { "render scale", test_render_scale },
        { "2D draw order", test_draw_order },
        { "text estimate", test_text_estimate },
    };
    for (Test const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", test.name);
    }
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
