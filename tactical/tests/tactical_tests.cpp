// The real game, its libraries opened as the engine does, played for a few
// seconds: walking, shooting, charges, another building. No window.
//
//   tactical_tests <test, or "all"> <game library> <directory of its systems, or ""> <plugin library>...
#include "Controls.hpp"
#include "Level.hpp"
#include "animation/Model.hpp"
#include "audio/SoundQueue.hpp"
#include "components/Collider3D.hpp"
#include "components/Name.hpp"
#include "components/NativeDescriptions.hpp"
#include "components/RigidBody3D.hpp"
#include "ecs/EngineState.hpp"
#include "environment/loader/DLLoader.hpp"
#include "game/GameInterface.hpp"
#include "game/PluginInterface.hpp"
#ifdef SOLYPENGINE_EDITOR_TOOLS
    #include "game/SystemLibraries.hpp"
#endif
#include "graphics/AssetStore.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/Environment.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "input/InputEvents.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include "scene/Scene.hpp"
#include "systems/PoseSystem.hpp"
#include "systems/SkeletalAnimationSystem.hpp"
#include "systems/TransformSystem.hpp"
#include "ui/Values.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace tactical;
using input::KeyCode;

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

struct Game {
    // Before the registry: what's in it is their code.
    std::vector<std::unique_ptr<DLLdr::DLLoader<PluginInterface>>> plugin_loaders;
    DLLdr::DLLoader<GameInterface> loader;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    SystemLibraries systems;
#endif
    ecs::registry reg;
    std::unique_ptr<GameInterface> game;
    ecs::EngineState *state = nullptr;

    template<typename Library>
    void initialize(std::string const& owner, Library& library, ecs::Declarations const& declared)
    {
        reg.begin_owner(owner);
        declared.register_components(reg);
        library.on_init(reg);
        declared.add_systems(reg);
        reg.end_owner();
    }
    template<typename Loader>
    static ecs::Declarations declared_by(Loader const& from)
    {
        auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(from.find("solypengine_declarations"));
        return find ? *find() : ecs::Declarations {};
    }

    Game(char const *library, [[maybe_unused]] char const *systems_directory, std::vector<std::string> const& plugins)
    {
        describe_native_components(reg);
        reg.register_component<input::PlayerInput>();
        reg.register_component<input::InputBindings>();
        reg.register_component<components3d::NotOccluding>();
        reg.register_component<components3d::Pose>();
        reg.register_component<components3d::AnimationLayers>();
        reg.register_component<components3d::BoneRotations>();
        reg.register_component<components3d::AttachToBone>();
        reg.register_component<ecs::DrawnRotation>();
        reg.register_component<ecs::SceneObject>();
        reg.emplace_resource<renderer::WindowInfo>(1280, 720, "test");
        reg.emplace_resource<renderer::Environment>();
        reg.emplace_resource<renderer::CameraView>();
        reg.emplace_resource<renderer::TextMetrics>();
        reg.emplace_resource<input::ButtonInput<KeyCode>>();
        reg.emplace_resource<input::ButtonInput<input::MouseButton>>();
        reg.emplace_resource<assets::AssetStore>();
        reg.emplace_resource<anim::Models>();
        reg.emplace_resource<audio::SoundQueue>();
        state = &reg.emplace_resource<ecs::EngineState>();
        state->arguments = { "--seed=7" };
        reg.register_event<input::KeyEvent>(ecs::EventScope::Frame);
        reg.register_event<input::CursorMovedEvent>(ecs::EventScope::Frame);
        reg.register_event<input::MouseButtonEvent>(ecs::EventScope::Frame);
        reg.register_event<input::TextEvent>(ecs::EventScope::Frame);
        auto const clocks = reg.systems().add_system(std::make_unique<SkeletalAnimationSystem>());
        auto poses = reg.systems().add_system(std::make_unique<PoseSystem>());
        poses.depends_on(clocks);
        reg.systems().add_system(std::make_unique<TransformSystem>()).depends_on(poses);

        for (std::string const& path : plugins) {
            auto& from = *plugin_loaders.emplace_back(std::make_unique<DLLdr::DLLoader<PluginInterface>>());
            from.open(path);
            auto const plugin = from.getSym("starter");
            initialize(path, *plugin, declared_by(from));
        }
        loader.open(library);
        game = loader.getSym("starter");
        ecs::Declarations declared = declared_by(loader);
#ifdef SOLYPENGINE_EDITOR_TOOLS
        if (auto const headers = reinterpret_cast<char const *(*)()>(loader.find("solypengine_shared_headers"))) {
            systems.open(systems_directory, headers(), std::move(declared));
            declared = systems.declarations();
        }
#endif
        initialize("game", *game, declared);
        reg.systems().build_dependencies(false);
        reg.run_startup_systems();
    }
    ~Game()
    {
        reg.delete_all_entities();
        reg.unload_owner("game");
        game.reset();
    }

    // As Core::run does, one tick a frame.
    void frame(int count = 1)
    {
        constexpr float kTick = 1.0f / 60.0f;
        for (int i = 0; i < count; ++i) {
            reg.run_input_systems(kTick);
            reg.run_tick(kTick * state->effective_time_scale());
            auto& held = *reg.get_components<input::PlayerInput>()[level().player];
            held.previous_buttons = held.buttons;
            resource<input::ButtonInput<KeyCode>>().clear();
            reg.run_update_systems(kTick);
            reg.run_graphics_systems(kTick);
            std::vector<std::function<void(ecs::registry&)>> functions;
            functions.swap(state->between_frames);
            for (auto const& function : functions)
                function(reg);
        }
    }
    void tap(KeyCode key)
    {
        resource<input::ButtonInput<KeyCode>>().press(key);
        frame();
        resource<input::ButtonInput<KeyCode>>().release(key);
        frame();
    }
    void hold(std::uint32_t buttons, int frames)
    {
        input().buttons = buttons;
        frame(frames);
        input().buttons = 0;
        frame();
    }

    template<typename T>
    T& resource() { return *reg.resource<T>().operator->().operator->(); }
    Level& level() { return resource<Level>(); }
    template<typename T>
    T& player() { return *reg.get_components<T>()[level().player]; }
    input::PlayerInput& input() { return player<input::PlayerInput>(); }
    template<typename T>
    std::size_t count() { return reg.get_components<T>().used_indices().size(); }

    glm::vec3 eye() { return player<ecs::Transform>().get_local_position() + glm::vec3(0.0f, 0.0f, kEyeHeight); }
    void look_at(glm::vec3 point)
    {
        glm::vec3 const way = glm::normalize(point - eye());
        input().axes[controls::kYawAxis] = std::atan2(way.y, way.x);
        input().axes[controls::kPitchAxis] = -glm::degrees(std::asin(way.z));
    }
    // In the middle of a hitbox, as the physics has it.
    glm::vec3 middle(std::size_t hitbox)
    {
        auto const& collider = *reg.get_components<physics::Collider3D>()[hitbox];
        return glm::vec3(reg.get_components<ecs::GlobalTransform>()[hitbox]->matrix * glm::vec4(collider.offset, 1.0f));
    }
    std::size_t hitbox_of(ecs::entity target, BodyPart part)
    {
        auto& hitboxes = reg.get_components<Hitbox>();
        for (std::size_t const id : hitboxes.used_indices())
            if (hitboxes[id]->target == target && hitboxes[id]->part == part)
                return id;
        CHECK(false, "no hitbox");
        return 0;
    }
    std::vector<ecs::entity> targets()
    {
        std::vector<ecs::entity> all;
        for (std::size_t const id : reg.get_components<Target>().used_indices())
            all.push_back(reg.entity_from_index(id));
        return all;
    }
    Target& target(ecs::entity entity) { return *reg.get_components<Target>()[entity]; }
    // Somewhere in its room with a clear view of it, one shot down the sights.
    bool shoot_at(ecs::entity entity, BodyPart part)
    {
        glm::vec3 const feet = reg.get_components<ecs::Transform>()[entity]->get_local_position();
        std::size_t const hitbox = hitbox_of(entity, part);
        // From far enough to see under its big head.
        for (int i = 0; i < 64; ++i) {
            float const angle = static_cast<float>(i % 16) * 0.3927f;
            float const away = 320.0f - static_cast<float>(i / 16) * 70.0f;
            glm::vec3 const from = feet + glm::vec3(std::cos(angle), std::sin(angle), 0.0f) * away;
            glm::vec3 const way = middle(hitbox) - from - glm::vec3(0.0f, 0.0f, kEyeHeight);
            auto const first = resource<physics::PhysicsWorld3D>().raycast(from + glm::vec3(0.0f, 0.0f, kEyeHeight), way, 1000.0f,
                channel::kHitbox | channel::kShot, true);
            if (level().building.trace(from + glm::vec3(0.0f, 0.0f, 30.0f), feet - from, away)
                || level().building.trace(from + glm::vec3(0.0f, 0.0f, kEyeHeight), way, glm::length(way))
                || !first || reg.get_components<Hitbox>()[first->id]->part != part)
                continue;
            player<ecs::Transform>().teleport(from);
            player<physics::RigidBody3D>().linear_velocity = {};
            player<Weapon>().aim = 1.0f;
            player<Weapon>().cooldown = 0.0f;
            player<Weapon>().ammo = Weapon::kMagazine;
            look_at(middle(hitbox));
            hold(controls::kFire | controls::kAim, 1);
            return true;
        }
        return false;
    }
};

void test_start(Game& g)
{
    Level& level = g.level();
    CHECK(level.seed == 7, "seed %u", level.seed);
    CHECK(level.targets == static_cast<int>(g.count<Target>()) && level.targets >= 5, "%d targets", level.targets);
    CHECK(g.count<Hitbox>() == g.count<Target>() * 12, "%zu hitboxes", g.count<Hitbox>());
    CHECK(std::abs(g.player<ecs::Transform>().get_local_position().z) < 2.0f, "the player isn't on the ground");
    // The hitboxes are where the body is: the head over the legs.
    for (ecs::entity const target : g.targets()) {
        float const head = g.middle(g.hitbox_of(target, BodyPart::Head)).z;
        float const leg = g.middle(g.hitbox_of(target, BodyPart::Leg)).z;
        CHECK(head > 110.0f && head < 170.0f && leg < 60.0f, "head at %.0f, leg at %.0f", static_cast<double>(head), static_cast<double>(leg));
    }

    // What is seen, held and shot go the same way.
    g.input().axes[controls::kYawAxis] = 0.7f;
    g.input().axes[controls::kPitchAxis] = 25.0f;
    glm::vec3 const look = controls::look_direction(g.input());
    CHECK(glm::length(controls::look_rotation(g.input()) * glm::vec3(0.0f, -1.0f, 0.0f) - look) < 0.001f, "the weapon points elsewhere");
    g.frame();
    auto const view = renderer::camera_view(*g.reg.get_components<components3d::Camera>()[level.view],
        ecs::GlobalTransform{ .matrix = glm::translate(glm::mat4(1.0f), g.eye()) * glm::mat4_cast(controls::look_rotation(g.input())) }, 1280.0f, 720.0f);
    CHECK(glm::length(view.screen_to_direction({ 640.0f, 360.0f }) - look) < 0.001f, "the camera looks elsewhere");
    g.input().axes[controls::kYawAxis] = controls::kStartYaw;
    g.input().axes[controls::kPitchAxis] = 0.0f;

    // Walks in by the door, not through the wall.
    g.hold(controls::kForward, 90);
    CHECK(g.player<ecs::Transform>().get_local_position().y < -60.0f, "stopped at %.0f", static_cast<double>(g.player<ecs::Transform>().get_local_position().y));
    glm::vec3 wall = cell_center({ level.building.entrance(), 0 });
    wall.x += 200.0f;
    wall.y = 120.0f;
    g.player<ecs::Transform>().teleport(wall);
    g.hold(controls::kForward, 60);
    float const y = g.player<ecs::Transform>().get_local_position().y;
    CHECK(y > kPlayerRadius - 5.0f && y < 60.0f, "in the wall, at %.0f", static_cast<double>(y));
}

void test_targets(Game& g)
{
    auto const targets = g.targets();
    CHECK(g.shoot_at(targets[0], BodyPart::Head), "no view of its head");
    CHECK(g.target(targets[0]).down && g.level().targets_down == 1, "alive, at %.0f", static_cast<double>(g.target(targets[0]).health));

    CHECK(g.shoot_at(targets[1], BodyPart::Torso), "no view of its torso");
    CHECK(!g.target(targets[1]).down && g.target(targets[1]).health == 60.0f, "at %.0f", static_cast<double>(g.target(targets[1]).health));
    CHECK(g.shoot_at(targets[1], BodyPart::Torso) && g.shoot_at(targets[1], BodyPart::Torso), "no view of its torso");
    CHECK(g.target(targets[1]).down && g.level().targets_down == 2, "alive after three");

    CHECK(g.shoot_at(targets[2], BodyPart::Leg), "no view of its legs");
    CHECK(g.target(targets[2]).crippled && !g.target(targets[2]).down, "still standing");
    float const standing = g.middle(g.hitbox_of(targets[2], BodyPart::Head)).z;
    g.frame(60);
    float const sitting = g.middle(g.hitbox_of(targets[2], BodyPart::Head)).z;
    CHECK(sitting < standing - 5.0f, "its head goes from %.0f to %.0f", static_cast<double>(standing), static_cast<double>(sitting));
    CHECK(g.level().shots == g.level().shots_hit && g.level().shots == 5, "%d hits of %d", g.level().shots_hit, g.level().shots);
}

// A soft wall, seen from the middle of a cell: where to stand, where to look.
struct View {
    glm::vec3 feet, wall;
    Building::Hit hit;
};
std::optional<View> find_wall(Building const& building, Material material)
{
    for (int y = 0; y < kCellsY; ++y)
        for (int x = 0; x < kCellsX; ++x)
            for (glm::vec3 const way : { glm::vec3{ 1, 0, 0 }, glm::vec3{ 0, 1, 0 } }) {
                glm::vec3 const feet = cell_center({ x, y });
                // Off the middle of the cell: not facing a door or a window.
                auto const hit = building.trace(feet + glm::vec3(0.0f, 0.0f, kEyeHeight), way, 150.0f);
                if (hit && hit->material == material && building.at(hit->block - glm::ivec3(0, 0, 6)) == material)
                    return View{ feet, hit->point, *hit };
            }
    return std::nullopt;
}

void test_walls(Game& g)
{
    auto const soft = find_wall(g.level().building, Material::Soft);
    auto const hard = find_wall(g.level().building, Material::Hard);
    CHECK(soft && hard, "no such walls");
    if (!soft || !hard)
        return;
    auto const stand = [&g](View const& view) {
        g.player<ecs::Transform>().teleport(view.feet);
        g.player<Weapon>() = Weapon{ .aim = 1.0f };
        g.look_at(view.wall);
    };

    stand(*soft);
    g.hold(controls::kFire | controls::kAim, 1);
    CHECK(g.level().building.at(soft->hit.block) == Material::None, "the block is still there");
    CHECK(g.player<Weapon>().ammo == Weapon::kMagazine - 1 && g.input().axes[controls::kPitchAxis] < 0.0f, "no recoil");
    CHECK(g.count<Lifetime>() > 0, "no debris");

    stand(*hard);
    g.hold(controls::kFire | controls::kAim, 1);
    CHECK(g.level().building.at(hard->hit.block) == Material::Hard, "the hard wall gave way");
    g.hold(controls::kCharge, 1);
    CHECK(g.count<Charge>() == 0, "a charge on a hard wall");

    // Blown open: one walks through, and what is shown is what is left.
    // Beside the hole just made.
    stand(*soft);
    g.look_at(soft->wall - glm::vec3(0.0f, 0.0f, 60.0f));
    g.hold(controls::kCharge, 1);
    CHECK(g.count<Charge>() == 1 && g.player<Weapon>().charges == 2, "no charge");
    g.frame(100);
    CHECK(g.count<Charge>() == 0, "it didn't blow");
    for (int z = 0; z < kDoorHeight; ++z)
        CHECK(g.level().building.at({ soft->hit.block.x, soft->hit.block.y, z }) == Material::None, "block %d is left", z);
    g.hold(controls::kForward, 45);
    float const gone = glm::dot(g.player<ecs::Transform>().get_local_position() - soft->wall, -soft->hit.normal);
    CHECK(gone > 50.0f, "stopped at %.0f", static_cast<double>(gone));
    std::size_t boxes = 0;
    for (auto const& chunk : g.level().chunks)
        for (ecs::entity const& entity : chunk) {
            CHECK(g.reg.is_entity_valid(entity) && g.reg.get_components<physics::Collider3D>().contains(entity), "a box is gone");
            ++boxes;
        }
    std::size_t wanted = 0;
    for (int chunk = 0; chunk < Building::kChunksX * Building::kChunksY; ++chunk)
        wanted += g.level().building.boxes(chunk).size();
    CHECK(boxes == wanted, "%zu boxes, not %zu", boxes, wanted);
    g.frame(300);
    CHECK(g.count<Lifetime>() <= 1, "%zu pieces stay", g.count<Lifetime>());
}

void test_flow(Game& g)
{
    g.player<Weapon>() = Weapon{};
    g.hold(controls::kFire, 200);
    CHECK(g.player<Weapon>().ammo == 0, "%d left", g.player<Weapon>().ammo);
    g.hold(controls::kReload, 1);
    g.frame(115);
    CHECK(g.player<Weapon>().ammo == Weapon::kMagazine, "not reloaded");

    float const time = g.level().time;
    g.tap(KeyCode::Escape);
    g.frame(30);
    CHECK(g.level().paused && g.level().time - time < 0.1f, "not paused");
    CHECK(g.resource<ui::Values>().text("banner").starts_with("Pause"), "the pause isn't told");
    g.tap(KeyCode::Escape);
    g.frame(2);
    CHECK(!g.level().paused && g.level().time > time, "still paused");

    // The same again: as at the start, nothing left behind.
    g.tap(KeyCode::B);
    g.frame(3);
    std::size_t const entities = g.reg.alive_entity_count();
    CHECK(g.level().seed == 7 && g.level().targets_down == 0 && g.level().shots == 0, "not started again");
    CHECK(!find_wall(g.level().building, Material::Soft) || g.count<Lifetime>() == 0, "debris left");
    g.tap(KeyCode::B);
    g.frame(3);
    CHECK(g.reg.alive_entity_count() == entities, "%zu entities, %zu before", g.reg.alive_entity_count(), entities);
    for (int i = 0; i < 5; ++i) {
        g.tap(KeyCode::N);
        g.frame(20);
        CHECK(g.level().targets == static_cast<int>(g.count<Target>()) && g.level().targets_down == 0, "building %u", g.level().seed);
        CHECK(std::abs(g.player<ecs::Transform>().get_local_position().z) < 2.0f, "the player falls, building %u", g.level().seed);
    }

    for (ecs::entity const target : g.targets())
        g.target(target).health = 1.0f;
    int shot = 0;
    for (ecs::entity const target : g.targets())
        shot += g.shoot_at(target, BodyPart::Head);
    CHECK(shot == g.level().targets && g.level().won(), "%d of %d down, building %u", g.level().targets_down, g.level().targets, g.level().seed);
    g.frame(2);
    CHECK(g.resource<ui::Values>().text("banner").find("sécurisé") != std::string::npos, "the end isn't told");
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s <test> <game library> <directory of its systems, or \"\"> <plugin library>...\n"
            "Plays the tactical game a little, without a window. <test>: start, targets, walls, flow or all.\nExample: ctest --test-dir build -R tactical\n", argv[0]);
        return 0;
    }
    if (argc < 5) {
        std::printf("libraries missing, see --help\n");
        return 2;
    }
    struct Test {
        char const *name;
        void (*run)(Game&);
    };
    for (Test const& test : { Test{ "start", test_start }, Test{ "targets", test_targets }, Test{ "walls", test_walls }, Test{ "flow", test_flow } }) {
        if (std::strcmp(argv[1], "all") && std::strcmp(argv[1], test.name))
            continue;
        int const before = g_failures;
        Game game(argv[2], argv[3], { argv + 4, argv + argc });
        game.frame(60);
        test.run(game);
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 && g_checks > 0 ? 0 : 1;
}
