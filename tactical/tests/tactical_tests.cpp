// The real game, its libraries opened as the engine does, played for a few
// seconds: walking, shooting, charges, another building. No window.
//
//   tactical_tests <test, or "all"> <game library> <directory of its systems, or ""> <plugin library>...
#include "Controls.hpp"
#include "Level.hpp"
#include "Net.hpp"
#include "SoldierShape.hpp"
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
#include "systems/PlayerInputSystem.hpp"
#include "systems/PoseSystem.hpp"
#include "systems/SkeletalAnimationSystem.hpp"
#include "systems/TransformSystem.hpp"
#include "ui/Values.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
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

    Game(char const *library, [[maybe_unused]] char const *systems_directory, std::vector<std::string> const& plugins,
        std::vector<std::string> arguments = { "--seed=7" }, bool headless = false)
    {
        describe_native_components(reg);
        reg.register_component<input::PlayerInput>();
        reg.register_component<input::InputBindings>();
        reg.register_component<components3d::NotOccluding>();
        reg.register_component<components3d::MaterialColors>();
        reg.register_component<components3d::CuboidChunk>();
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
        state->arguments = std::move(arguments);
        state->headless = headless;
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
            ++state->tick;
            reg.run_tick(kTick * state->effective_time_scale());
            for (auto& held : reg.get_components<input::PlayerInput>())
                if (held)
                    held->previous_buttons = held->buttons;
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
    // The robots don't fight back nor go around, for what isn't about that.
    void disarm()
    {
        for (ecs::entity const entity : targets()) {
            target(entity).cooldown = 1e6f;
            target(entity).stays = true;
        }
    }
    Target& target(ecs::entity entity) { return *reg.get_components<Target>()[entity]; }
    // Nothing there up to the head, over a little more than the player.
    bool free_at(glm::vec3 feet)
    {
        for (float const x : { -40.0f, -20.0f, 0.0f, 20.0f, 40.0f })
            for (float const y : { -40.0f, -20.0f, 0.0f, 20.0f, 40.0f })
                if (level().building.trace(feet + glm::vec3(x, y, 5.0f), { 0.0f, 0.0f, 1.0f }, 175.0f)
                    // Nor a crate or a robot, which would push the player.
                    || resource<physics::PhysicsWorld3D>().raycast(feet + glm::vec3(x, y, 175.0f), { 0.0f, 0.0f, -1.0f }, 170.0f, channel::kSolid))
                    return false;
        return true;
    }
    // Somewhere in its room with a clear view of it, one shot down the sights.
    bool shoot_at(ecs::entity entity, BodyPart part)
    {
        glm::vec3 const feet = reg.get_components<ecs::Transform>()[entity]->get_local_position();
        // Any of them: one leg may hide the other.
        std::vector<std::size_t> parts;
        auto& hitboxes = reg.get_components<Hitbox>();
        for (std::size_t const id : hitboxes.used_indices())
            if (hitboxes[id]->target == entity && hitboxes[id]->part == part)
                parts.push_back(id);
        // From far enough to see under its big head.
        for (int k = 0; k < 160 * static_cast<int>(parts.size()); ++k) {
            std::size_t const hitbox = parts[static_cast<std::size_t>(k / 160)];
            int const i = k % 160;
            float const angle = static_cast<float>(i % 32) * 0.19635f;
            float const away = 320.0f - static_cast<float>(i / 32) * 55.0f;
            glm::vec3 const from = feet + glm::vec3(std::cos(angle), std::sin(angle), 0.0f) * away;
            glm::vec3 const way = middle(hitbox) - from - glm::vec3(0.0f, 0.0f, kEyeHeight);
            auto const first = resource<physics::PhysicsWorld3D>().raycast(from + glm::vec3(0.0f, 0.0f, kEyeHeight), way, 1000.0f,
                channel::kHitbox | channel::kShot, true);
            if (!free_at(from)
                || level().building.trace(from + glm::vec3(0.0f, 0.0f, kEyeHeight), way, glm::length(way))
                || !first || !hitboxes[first->id] || hitboxes[first->id]->part != part || hitboxes[first->id]->target != entity)
                continue;
            player<ecs::Transform>().teleport(from);
            player<physics::RigidBody3D>().linear_velocity = {};
            player<Weapon>().aim = 1.0f;
            player<Weapon>().cooldown = 0.0f;
            player<Weapon>().ammo = kGuns[0].magazine;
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
    CHECK(g.count<Hitbox>() == g.count<Target>() * 13, "%zu hitboxes", g.count<Hitbox>());
    CHECK(std::abs(g.player<ecs::Transform>().get_local_position().z) < 2.0f, "the player isn't on the ground");
    // The hitboxes are where the body is: the head over the legs.
    for (ecs::entity const target : g.targets()) {
        float const feet = g.reg.get_components<ecs::Transform>()[target]->get_local_position().z;
        float const head = g.middle(g.hitbox_of(target, BodyPart::Head)).z - feet;
        float const leg = g.middle(g.hitbox_of(target, BodyPart::Leg)).z - feet;
        CHECK(head > 145.0f && head < 180.0f && leg < 90.0f, "head at %.0f, leg at %.0f", static_cast<double>(head), static_cast<double>(leg));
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

// How fast it goes, and what the keys do.
void test_keys(Game& g)
{
    auto const speed = [&g](std::uint32_t buttons, int frames = 40) {
        g.player<ecs::Transform>().teleport({ 0.0f, 900.0f, 0.0f });
        g.input().buttons = buttons;
        g.frame(frames);
        float const now = glm::length(glm::vec2(g.player<physics::RigidBody3D>().linear_velocity));
        g.input().buttons = 0;
        g.frame(20);
        return now;
    };
    using namespace controls;
    float const usual = speed(kForward), slow = speed(kForward | kWalk), sprint = speed(kForward | kSprint);
    CHECK(slow < usual * 0.7f && sprint > usual * 1.3f, "%.0f slowly, %.0f, %.0f at most", static_cast<double>(slow), static_cast<double>(usual), static_cast<double>(sprint));
    CHECK(speed(kForward | kWalk | kSprint) == sprint, "the slow walk stops the sprint");
    CHECK(speed(kBack | kSprint) == usual && speed(kForward | kSprint | kLeanLeft) == slow, "it sprints when it can't");
    // Aiming: the same whatever else, and from its first moments.
    float const aiming = speed(kForward | kAim);
    CHECK(aiming > 0.0f && aiming < slow, "%.0f aiming", static_cast<double>(aiming));
    for (std::uint32_t const others : { kSprint, kWalk, kCrouch, kLeanLeft, kCrouch | kLeanRight, kSprint | kCrouch })
        CHECK(std::abs(speed(kForward | kAim | others) - aiming) < 0.5f, "another speed aiming with %u", others);
    CHECK(std::abs(speed(kForward | kAim, 6) - aiming) < 0.5f && std::abs(speed(kLeft | kAim) - aiming) < 0.5f, "its speed changes as it aims");
    CHECK(speed(kForward | kSprint | kCrouch) < slow, "it sprints crouched");

    // Down the sights, the mouse turns the view slower; as before once back.
    auto const turning = [&g] { return g.player<input::InputBindings>().mouse_axes[0].scale; };
    g.input().buttons = kAim;
    g.frame(20);
    CHECK(std::abs(turning() - kYawSpeed * kAimedSpeed) < 1e-6f, "aiming, the mouse turns %f", static_cast<double>(turning()));
    g.input().buttons = 0;
    g.frame(20);
    CHECK(std::abs(turning() - kYawSpeed) < 1e-6f, "at the hip, the mouse turns %f", static_cast<double>(turning()));

    // The keys, through the engine: AZERTY's A is Q here.
    ecs::registry reg;
    reg.register_component<input::PlayerInput>();
    reg.register_component<input::InputBindings>();
    auto& keys = reg.emplace_resource<input::ButtonInput<KeyCode>>();
    reg.emplace_resource<input::ButtonInput<input::MouseButton>>();
    reg.emplace_resource<ecs::EngineState>();
    reg.register_event<input::CursorMovedEvent>(ecs::EventScope::Frame);
    reg.systems().add_system(std::make_unique<PlayerInputSystem>());
    reg.systems().build_dependencies(false);
    ecs::entity const player = reg.create_entity(input::PlayerInput{}, bindings());
    auto const after = [&](KeyCode key, bool down) {
        down ? keys.press(key) : keys.release(key);
        // Several frames before a tick has seen it.
        for (int i = 0; i < 3; ++i)
            reg.run_input_systems(0.01f);
        keys.clear();
        reg.run_input_systems(0.01f);
        return reg.get_components<input::PlayerInput>()[player]->buttons;
    };
    std::pair<KeyCode, std::uint32_t> const held[] = { { KeyCode::E, kJump }, { KeyCode::Space, kLeanRight }, { KeyCode::LeftAlt, kLeanLeft },
        { KeyCode::Fn, kCrouch }, { KeyCode::LeftControl, kCrouch }, { KeyCode::LeftShift, kSprint } };
    for (auto const& [key, button] : held)
        CHECK(after(key, true) == button && after(key, false) == 0u, "key %d isn't button %u", static_cast<int>(key), button);
    CHECK(after(KeyCode::Q, true) == kWalk && after(KeyCode::Q, false) == kWalk, "the slow walk doesn't stay");
    CHECK(after(KeyCode::W, true) == (kWalk | kForward) && after(KeyCode::W, false) == kWalk, "another key changes the slow walk");
    // Paused with it down: not a new press.
    auto& paused = reg.get_components<input::InputBindings>()[player]->enabled;
    paused = false;
    CHECK(after(KeyCode::Q, true) == 0u, "it walks while paused");
    paused = true;
    CHECK(after(KeyCode::Q, true) == kWalk && after(KeyCode::Q, false) == kWalk, "the pause stops the slow walk");
    CHECK(after(KeyCode::Q, true) == 0u && after(KeyCode::Q, false) == 0u, "the slow walk doesn't stop");
}

void test_targets(Game& g)
{
    auto const targets = g.targets();
    CHECK(g.shoot_at(targets[0], BodyPart::Head), "no view of its head");
    CHECK(g.target(targets[0]).down && g.level().targets_down == 1, "alive, at %.0f", static_cast<double>(g.target(targets[0]).health));
    g.frame();
    CHECK(g.level().hud.marker > 0.0f && g.level().hud.brought_down, "no red hit marker");
    CHECK(g.resource<ui::Values>().text("feed0").find("TÊTE") != std::string::npos, "the feed says \"%s\"", g.resource<ui::Values>().text("feed0").c_str());

    CHECK(g.shoot_at(targets[1], BodyPart::Torso), "no view of its torso");
    CHECK(!g.target(targets[1]).down && g.target(targets[1]).health == 60.0f, "at %.0f", static_cast<double>(g.target(targets[1]).health));
    CHECK(g.level().hud.marker > 0.0f && !g.level().hud.brought_down && g.resource<ui::Values>().text("ammo") == "29", "no white hit marker, or %s rounds",
        g.resource<ui::Values>().text("ammo").c_str());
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

// Another player: what they look like, and that they get hurt.
void test_friends(Game& g)
{
    glm::vec3 const me(0.0f, 900.0f, 0.0f);
    glm::vec3 const there = me + glm::vec3(0.0f, 100.0f, 0.0f);
    ecs::Transform transform;
    transform.set_local_position(there);
    ecs::entity const mate = g.reg.create_entity(std::move(transform), Soldier{}, Stance{}, Health{});
    SoldierState& state = g.reg.get_components<Soldier>()[mate]->state;
    // Whatever they do, their rifle points where they look.
    struct { float yaw, pitch, crouch, lean, aim; } const poses[] = { { 0.5f, 0.0f, 0.0f, 0.0f, 0.0f }, { 2.0f, -40.0f, 0.0f, 0.0f, 1.0f }, { -1.0f, 30.0f, 1.0f, 0.0f, 0.0f }, { 3.0f, 20.0f, 0.0f, 1.0f, 1.0f }, { 3.0f, -20.0f, 1.0f, -1.0f, 1.0f } };
    for (auto const& pose : poses) {
        state.yaw = pose.yaw;
        state.pitch = pose.pitch;
        state.crouch = pose.crouch;
        state.lean = pose.lean;
        state.aim = pose.aim;
        for (std::uint8_t const pace : { 0, 1, 2 }) {
            state.pace = pace;
            g.frame(40);
            std::vector<std::size_t> held;
            for (std::size_t const id : g.reg.get_components<HeldWeapon>().used_indices())
                if (HeldWeapon const& weapon = *g.reg.get_components<HeldWeapon>()[id]; !weapon.sight && g.reg.get_components<SoldierBody>()[weapon.by])
                    held.push_back(id);
            CHECK(g.count<SoldierBody>() == 1 && held.size() == 1, "%zu bodies, %zu rifles", g.count<SoldierBody>(), held.size());
            if (held.size() != 1)
                return;
            glm::mat4 const& rifle = g.reg.get_components<ecs::GlobalTransform>()[held.front()]->matrix;
            float const up = -glm::radians(pose.pitch);
            glm::vec3 const look(std::cos(pose.yaw) * std::cos(up), std::sin(pose.yaw) * std::cos(up), std::sin(up));
            float const off = glm::degrees(std::acos(std::min(glm::dot(glm::normalize(glm::vec3(rifle * glm::vec4(0.0f, -1.0f, 0.0f, 0.0f))), look), 1.0f)));
            float const high = rifle[3].z;
            CHECK(off < 4.0f && high > (pose.crouch > 0.0f ? 50.0f : 110.0f) && high < 190.0f, "%.1f degrees off, %.0f high, at pitch %.0f, crouch %.0f, lean %.0f, pace %d",
                static_cast<double>(off), static_cast<double>(high), static_cast<double>(pose.pitch), static_cast<double>(pose.crouch), static_cast<double>(pose.lean), pace);
        }
    }

    // Its feet push back what it goes to, whichever way: the one on the ground.
    state = {};
    std::size_t const legs = g.reg.get_components<SoldierBody>().used_indices().front();
    auto const bone = [&](char const *name) {
        return glm::vec3((*anim::bone_placement(*g.reg.get_components<components3d::Pose>()[legs], *g.reg.get_components<components3d::MeshRenderer>()[legs],
            *g.reg.get_components<ecs::GlobalTransform>()[legs], name))[3]);
    };
    for (std::uint8_t const pace : { 1, 2 })
        for (std::uint8_t way = 0; way < 8; ++way) {
            state.pace = pace;
            state.way = way;
            g.frame(20);
            glm::vec2 pushed{ 0.0f };
            for (int i = 0; i < 60; ++i) {
                glm::vec3 const left = bone("Foot.L"), right = bone("Foot.R");
                g.frame(1);
                pushed += glm::vec2(left.z < right.z ? bone("Foot.L") - left : bone("Foot.R") - right);
            }
            float const angle = state.yaw + glm::radians(45.0f) * static_cast<float>(way);
            glm::vec2 const to{ std::cos(angle), std::sin(angle) };
            CHECK(glm::dot(glm::normalize(-pushed), to) > 0.9f, "pace %d, way %d: goes to %.1f %.1f", pace, way, static_cast<double>(-pushed.x), static_cast<double>(-pushed.y));
        }
    // Aiming brings the gun up to its eyes; reloading, the left hand to the belt.
    state = {};
    g.frame(40);
    float const hip = bone("Wrist.R").z;
    float const guard = bone("Wrist.L").z;
    state.reloading = true;
    float belt = guard;
    for (int i = 0; i < 100; ++i) {
        g.frame(1);
        belt = std::min(belt, bone("Wrist.L").z);
    }
    state.reloading = false;
    state.aim = 1.0f;
    g.frame(40);
    CHECK(bone("Wrist.R").z > hip + 12.0f && belt < guard - 12.0f, "its hand at %.0f, then %.0f; the other at %.0f, then %.0f", static_cast<double>(hip),
        static_cast<double>(bone("Wrist.R").z), static_cast<double>(guard), static_cast<double>(belt));
    state = {};

    Health& health = *g.reg.get_components<Health>()[mate];
    Stance& stance = *g.reg.get_components<Stance>()[mate];
    auto const shoot = [&](glm::vec3 point) {
        g.player<ecs::Transform>().teleport(me - glm::vec3(0.0f, 200.0f, 0.0f));
        g.player<physics::RigidBody3D>().linear_velocity = {};
        g.player<Weapon>().aim = 1.0f;
        g.player<Weapon>().cooldown = 0.0f;
        g.player<Weapon>().swing = 0.0f;
        g.player<Weapon>().ammo = kGuns[0].magazine;
        g.look_at(there + point);
        float const before = health.left;
        g.hold(controls::kFire | controls::kAim, 1);
        return before - health.left;
    };
    // Its hitbox on its model, whatever it does: each joint where its bone is,
    // a bullet in its head there, none just over it.
    state.yaw = -std::numbers::pi_v<float> / 2.0f;
    state.pace = 0;
    for (float const pitch : { -60.0f, 0.0f, 60.0f })
        for (float const crouch : { 0.0f, 1.0f })
            for (float const lean : { -1.0f, 0.0f, 1.0f }) {
                // One and the other in every place.
                state.aim = state.aim > 0.0f ? 0.0f : 1.0f;
                state.pitch = pitch;
                state.crouch = crouch;
                state.lean = lean;
                stance = stance_of(state);
                g.frame(40);
                std::size_t const body = g.reg.get_components<SoldierBody>().used_indices().front();
                auto const joints = joints_of(stance, there);
                float worst = 0.0f;
                std::string_view where = "";
                for (std::size_t i = 0; i < joint::kCount; ++i) {
                    auto const at = anim::bone_placement(*g.reg.get_components<components3d::Pose>()[body],
                        *g.reg.get_components<components3d::MeshRenderer>()[body], *g.reg.get_components<ecs::GlobalTransform>()[body], joint::kBones[i]);
                    // The Head bone is at the bottom of the head, its z up the head.
                    float const off = at ? glm::distance(glm::vec3(*at * glm::vec4(0.0f, 0.0f, i == joint::Head ? 11.4f : 0.0f, 1.0f)), joints[i]) : 999.0f;
                    if (off > worst) {
                        worst = off;
                        where = joint::kBones[i];
                    }
                }
                CHECK(worst < 3.0f, "its %s %.1f off its hitbox, pitch %.0f, crouch %.0f, lean %.0f", where.data(), static_cast<double>(worst),
                    static_cast<double>(pitch), static_cast<double>(crouch), static_cast<double>(lean));
                glm::vec3 const head = joints[joint::Head] - there;
                health.left = 100.0f;
                float const in_head = shoot(head);
                health.left = 100.0f;
                float const over = shoot(head + glm::vec3(0.0f, 0.0f, 25.0f));
                health.left = 100.0f;
                // Aiming up, its arms and rifle are in front of its head, and over it.
                CHECK(pitch < 0.0f ? in_head > 0.0f : in_head == 100.0f && over == 0.0f, "%.0f in its head, %.0f over it, pitch %.0f, crouch %.0f, lean %.0f", static_cast<double>(in_head),
                    static_cast<double>(over), static_cast<double>(pitch), static_cast<double>(crouch), static_cast<double>(lean));
            }
    state.pitch = state.crouch = state.lean = state.aim = 0.0f;
    stance = stance_of(state);
    auto const joints = joints_of(stance, glm::vec3(0.0f));
    // Its hitbox shows as wires, from F3 to F3.
    g.tap(KeyCode::F3);
    state.round = g.level().round;
    g.frame(2);
    std::size_t wires = 0;
    for (std::size_t const id : g.reg.get_components<HitboxWire>().used_indices())
        wires += g.reg.get_components<components3d::CuboidChunk>()[id]->boxes().size();
    CHECK(g.count<HitboxWire>() == 1, "%zu entities for them", g.count<HitboxWire>());
    // The robots' follow their bones.
    auto const on_robots = [&g] {
        std::size_t count = 0;
        for (std::size_t const id : g.reg.get_components<Hitbox>().used_indices())
            count += g.reg.get_components<components3d::CuboidChunk>().contains(id) && g.reg.get_components<components3d::CuboidChunk>()[id]->boxes().size() == 12;
        return count;
    };
    CHECK(on_robots() == g.count<Hitbox>() && on_robots() > 0, "%zu of %zu hitboxes shown", on_robots(), g.count<Hitbox>());
    g.tap(KeyCode::F3);
    g.frame(2);
    CHECK(wires > 50 && g.count<HitboxWire>() == 0 && on_robots() == 0, "%zu wires, then %zu", wires, g.count<HitboxWire>());
    // Under its arms.
    CHECK(shoot({ 0.0f, 0.0f, 108.0f }) == 40.0f && health.hurt > 0.0f, "at %.0f, hit in the chest", static_cast<double>(health.left));
    CHECK(g.player<Soldier>().notice == Notice::Friend, "nobody is told");
    CHECK(shoot((joints[joint::UpperLegL] + joints[joint::LowerLegL]) * 0.5f) == 25.0f, "at %.0f, hit in the legs", static_cast<double>(health.left));
    CHECK(shoot({ 60.0f, 0.0f, 120.0f }) == 0.0f && shoot({ 24.0f, 0.0f, 170.0f }) == 0.0f, "hurt by a bullet beside");
    stance.crouch = 1.0f;
    CHECK(shoot({ 0.0f, 0.0f, 150.0f }) == 0.0f, "hurt by a bullet over the head");
    stance.crouch = 0.0f;
    // The blow, close.
    health.left = 100.0f;
    g.player<ecs::Transform>().teleport(me);
    g.look_at(there + glm::vec3(0.0f, 0.0f, 120.0f));
    g.hold(controls::kMelee, 1);
    CHECK(health.left == 50.0f, "at %.0f after a blow", static_cast<double>(health.left));
    CHECK(shoot({ 0.0f, 0.0f, 165.0f }) == 50.0f && health.left == 0.0f, "at %.0f, hit in the head", static_cast<double>(health.left));
    CHECK(shoot({ 0.0f, 0.0f, 120.0f }) == 0.0f && g.player<Health>().left == 100.0f, "a bullet still stops on the body");

    // A charge, not on whoever placed it.
    health.left = 100.0f;
    glm::vec3 const wall = me + glm::vec3(0.0f, 0.0f, 100.0f);
    glm::ivec3 const block(glm::floor((wall - block_corner(glm::ivec3(0))) / kBlock));
    ecs::Transform charge;
    charge.set_local_position(wall);
    g.player<ecs::Transform>().teleport(me - glm::vec3(0.0f, 100.0f, 0.0f));
    g.reg.create_entity(std::move(charge), Charge{ .left = 0.01f, .block = block, .normal = { 0.0f, 1.0f, 0.0f }, .by = g.level().player });
    g.frame(2);
    CHECK(health.left == 0.0f && g.player<Health>().left == 100.0f, "the blast leaves the other at %.0f", static_cast<double>(health.left));
}

// A soft wall, seen from the middle of a cell: where to stand, where to look.
struct View {
    glm::vec3 feet, wall;
    Building::Hit hit;
};
std::optional<View> find_wall(Game& g, Material material)
{
    Building const& building = g.level().building;
    for (int y = 4; y < kBlocks.y - 4; ++y)
        for (int x = 4; x < kBlocks.x - 4; ++x)
            for (glm::vec3 const way : { glm::vec3{ 1, 0, 0 }, glm::vec3{ 0, 1, 0 } }) {
                glm::vec3 const feet = on_floor({ x, y });
                if (!building.room_at(feet))
                    continue;
                // Not facing a door, a window, or furniture, on either side.
                auto const hit = building.trace(feet + glm::vec3(0.0f, 0.0f, kEyeHeight), way, 150.0f);
                if (!hit || hit->distance < 80.0f || hit->material != material)
                    continue;
                bool whole = true;
                for (int z = 0; z < kDoorHeight; ++z)
                    for (int i = -2; i <= 2; ++i)
                        whole = whole && building.at({ hit->block.x + (way.y != 0.0f ? i : 0), hit->block.y + (way.x != 0.0f ? i : 0), z }) == material;
                auto const low = building.trace(feet + glm::vec3(0.0f, 0.0f, 20.0f), way, 200.0f);
                // The slowest last.
                if (whole && low && std::abs(low->distance - hit->distance) < 1.0f && g.free_at(feet) && g.free_at(feet + way * (hit->distance + 80.0f))
                    && g.free_at(feet + way * (hit->distance + 120.0f)) && building.room_at(feet + way * (hit->distance + 80.0f)))
                    return View{ feet, hit->point, *hit };
            }
    return std::nullopt;
}

void test_loadout(Game& g)
{
    auto const take = [&g](std::uint8_t primary, std::uint8_t secondary, std::uint8_t kit) {
        g.level().style.loadout = { primary, secondary, kit };
        g.frame(3);
    };
    Weapon& weapon = g.player<Weapon>();
    // Down the sights, one bullet of the precision rifle goes through brick.
    auto const soft = find_wall(g, Material::Soft);
    CHECK(soft, "no light wall");
    if (!soft)
        return;
    take(3, 0, 0);
    CHECK(weapon.ammo == kGuns[3].magazine && weapon.spare == kGuns[4].magazine && weapon.charges == 4, "%d and %d rounds", weapon.ammo, weapon.spare);
    g.player<ecs::Transform>().teleport(soft->feet);
    weapon.aim = 1.0f;
    g.look_at(soft->wall);
    g.hold(controls::kFire | controls::kAim, 1);
    CHECK(g.level().building.at(soft->hit.block) == Material::None && weapon.ammo == kGuns[3].magazine - 1, "the wall holds, %d rounds", weapon.ammo);

    // The other gun keeps its own rounds, is not there at once, and shoots once
    // however long the button is held.
    g.look_at(soft->feet + glm::vec3(0.0f, 0.0f, 1000.0f));
    g.hold(controls::kSecondary, 1);
    CHECK(weapon.slot == 1 && weapon.ammo == kGuns[4].magazine && weapon.spare == kGuns[3].magazine - 1, "gun %d, %d rounds", weapon.slot, weapon.ammo);
    g.hold(controls::kFire, 5);
    CHECK(weapon.ammo == kGuns[4].magazine, "it shoots before it is there");
    g.frame(40);
    g.hold(controls::kFire, 40);
    CHECK(weapon.ammo == kGuns[4].magazine - 1, "%d rounds left", weapon.ammo);
    g.hold(controls::kReload, 1);
    g.hold(controls::kPrimary, 1);
    g.frame(120);
    CHECK(weapon.slot == 0 && weapon.ammo == kGuns[3].magazine - 1 && weapon.spare == kGuns[4].magazine - 1, "reloaded from the holster");

    // In the head, whatever the gun and the vest; not elsewhere.
    for (Gun const& gun : kGuns)
        CHECK(damage_to(BodyPart::Head) * gun.damage * 0.36f * kKits[1].armor >= 100.0f, "%s doesn't kill in the head through two walls", gun.name);
    take(0, 1, 0);
    g.hold(controls::kSecondary, 1);
    g.frame(40);
    auto const targets = g.targets();
    CHECK(g.shoot_at(targets[0], BodyPart::Head) && g.target(targets[0]).down, "alive, shot in the head by the weakest");
    CHECK(g.shoot_at(targets[1], BodyPart::Torso) && !g.target(targets[1]).down, "down in one shot in the body");

    // Every pellet goes, one cartridge.
    take(2, 1, 0);
    std::size_t const marks = g.count<Mark>();
    g.player<ecs::Transform>().teleport(soft->feet);
    g.look_at(soft->feet + glm::vec3(0.0f, 0.0f, 0.0f));
    g.hold(controls::kFire, 1);
    CHECK(weapon.ammo == kGuns[2].magazine - 1 && g.count<Mark>() >= marks + 4, "%zu marks more", g.count<Mark>() - marks);

    // Lighter is faster; the gun goes down while sprinting, and comes back up to shoot.
    auto const sprint = [&](std::uint8_t kit) {
        take(0, 0, kit);
        g.player<ecs::Transform>().teleport({ 0.0f, 900.0f, 0.0f });
        g.input().axes[controls::kYawAxis] = 0.0f;
        g.input().axes[controls::kPitchAxis] = 0.0f;
        g.input().buttons = controls::kForward | controls::kSprint;
        g.frame(30);
        return glm::length(glm::vec2(g.player<physics::RigidBody3D>().linear_velocity));
    };
    float const heavy = sprint(1), light = sprint(2);
    CHECK(heavy > kSprinting && light > heavy * 1.1f, "%.0f and %.0f", static_cast<double>(heavy), static_cast<double>(light));
    CHECK(weapon.run == 1.0f && g.player<Soldier>().state.pace == 3, "it doesn't look like sprinting: %.1f, pace %d", static_cast<double>(weapon.run), int(g.player<Soldier>().state.pace));
    g.input().buttons |= controls::kFire;
    g.frame(20);
    CHECK(weapon.run == 0.0f && weapon.ammo < kGuns[0].magazine, "it shoots as it sprints");
    // The others see which way it goes, that it aims and that it reloads.
    SoldierState const& seen = g.player<Soldier>().state;
    g.input().buttons = controls::kBack | controls::kAim;
    g.frame(30);
    CHECK(seen.way == 4 && seen.pace == 1 && seen.aim == 1.0f && !seen.in_the_air, "way %d, pace %d, aims %.1f", int(seen.way), int(seen.pace), static_cast<double>(seen.aim));
    g.input().buttons = controls::kRight | controls::kReload;
    g.frame(20);
    CHECK(seen.way == 2 && seen.reloading, "way %d, reloading %d", int(seen.way), int(seen.reloading));
    g.input().buttons = 0;
}

void test_walls(Game& g)
{
    auto const soft = find_wall(g, Material::Soft);
    auto const hard = find_wall(g, Material::Hard);
    CHECK(soft && hard, "no such walls, %d %d", soft.has_value(), hard.has_value());
    if (!soft || !hard)
        return;
    auto const stand = [&g](View const& view) {
        g.player<ecs::Transform>().teleport(view.feet);
        g.player<Weapon>() = Weapon{ .aim = 1.0f };
        g.look_at(view.wall);
    };

    stand(*soft);
    g.hold(controls::kFire | controls::kAim, 1);
    CHECK(g.level().building.at(soft->hit.block) == Material::Soft && g.count<Mark>() >= 2, "one bullet breaks it, or leaves no mark: %zu", g.count<Mark>());
    CHECK(g.player<Weapon>().ammo == kGuns[0].magazine - 1 && g.input().axes[controls::kPitchAxis] < 0.0f, "no recoil");
    for (int i = 1; i < kWallStrength; ++i) {
        stand(*soft);
        g.hold(controls::kFire | controls::kAim, 1);
    }
    g.frame(2);
    CHECK(g.level().building.at(soft->hit.block) == Material::None, "the block is still there");
    for (std::size_t const id : g.reg.get_components<Mark>().used_indices())
        CHECK(g.reg.get_components<Mark>()[id]->block != soft->hit.block, "a mark in the air");
    CHECK(g.count<Lifetime>() > 0, "no debris");

    stand(*hard);
    g.hold(controls::kFire | controls::kAim, 1);
    CHECK(g.level().building.at(hard->hit.block) == Material::Hard, "the hard wall gave way");
    g.hold(controls::kCharge, 1);
    CHECK(g.count<Charge>() == 0, "a charge on a hard wall");

    Building& building = g.level().building;
    glm::ivec3 const middle{ soft->hit.block.x, soft->hit.block.y, 0 };
    glm::ivec3 const along = std::abs(soft->hit.normal.x) > 0.5f ? glm::ivec3{ 0, 1, 0 } : glm::ivec3{ 1, 0, 0 };
    auto const fill = [&] {
        for (int i = -2; i <= 2; ++i)
            for (int z = 0; z < kDoorHeight; ++z)
                building.set(middle + along * i + glm::ivec3{ 0, 0, z }, Material::Soft);
    };
    auto const gone = [&] { return glm::dot(g.player<ecs::Transform>().get_local_position() - soft->wall, -soft->hit.normal); };
    auto const blow = [&](float height) {
        stand(*soft);
        g.look_at(glm::vec3(soft->wall.x, soft->wall.y, height));
        g.hold(controls::kCharge, 1);
        CHECK(g.count<Charge>() == 1 && g.player<Weapon>().charges == Weapon{}.charges - 1, "no charge");
        g.frame(100);
        CHECK(g.count<Charge>() == 0, "it didn't blow");
        g.look_at(glm::vec3(soft->wall.x, soft->wall.y, kEyeHeight));
    };
    auto const open_at = [&](int z) { return building.at(middle + glm::ivec3{ 0, 0, z }) == Material::None; };

    // Reinforced: not under bullets nor blows, only a charge.
    fill();
    for (int i = -2; i <= 2; ++i)
        for (int z = 0; z < kDoorHeight; ++z)
            building.set(middle + along * i + glm::ivec3{ 0, 0, z }, Material::Reinforced);
    stand(*soft);
    g.hold(controls::kFire | controls::kAim, 90);
    g.hold(controls::kMelee, 1);
    CHECK(building.at(soft->hit.block) == Material::Reinforced, "bullets or a blow break what is reinforced");
    blow(200.0f);
    CHECK(open_at(kWindowFrom) && open_at(kDoorHeight - 1), "a charge doesn't");

    // High, a window: one doesn't walk through, one climbs.
    fill();
    blow(200.0f);
    CHECK(!open_at(kWindowFrom - 1) && open_at(kWindowFrom) && open_at(kDoorHeight - 1), "not a window");
    g.hold(controls::kForward, 45);
    CHECK(gone() < 0.0f && g.player<Soldier>().can_climb, "at %.0f", static_cast<double>(gone()));
    g.hold(controls::kJump, 1);
    g.frame(60);
    CHECK(gone() > 40.0f && std::abs(g.player<ecs::Transform>().get_local_position().z) < 2.0f && g.player<Stance>().crouch == 0.0f,
        "climbed to %.0f", static_cast<double>(gone()));
    CHECK(g.player<physics::Collider3D>().channels == channel::kSolid, "it goes through walls");

    // Low: only crouched.
    fill();
    blow(60.0f);
    CHECK(open_at(0) && open_at(kHatchHeight - 1) && !open_at(kHatchHeight), "not a hatch");
    g.hold(controls::kForward, 45);
    CHECK(gone() < 0.0f, "through, standing");
    g.hold(controls::kForward | controls::kCrouch, 90);
    CHECK(gone() > 40.0f, "stopped at %.0f", static_cast<double>(gone()));

    // Blows: a hole, not in what is hard.
    fill();
    auto const close = [&](View const& view) {
        stand(view);
        g.player<ecs::Transform>().teleport(view.wall + view.hit.normal * 60.0f - glm::vec3(0.0f, 0.0f, view.wall.z));
        g.look_at(view.wall);
        g.hold(controls::kMelee, 1);
    };
    close(*soft);
    int holes = 0;
    for (int z = 0; z < kDoorHeight; ++z)
        holes += open_at(z);
    CHECK(holes == 3 && g.player<Weapon>().swing > 0.0f, "%d blocks broken", holes);
    close(*hard);
    CHECK(building.at(hard->hit.block) == Material::Hard, "the hard wall gave way");
    g.frame(10);

    // What is shown is what is left.
    std::size_t boxes = 0;
    for (auto const& chunk : g.level().chunks)
        for (ecs::entity const& entity : chunk) {
            // Solid, or the details of the chunk.
            bool const solid = g.reg.get_components<physics::Collider3D>().contains(entity);
            CHECK(g.reg.is_entity_valid(entity) && (solid || g.reg.get_components<components3d::CuboidChunk>().contains(entity)), "a box is gone");
            boxes += solid;
        }
    std::size_t wanted = 0;
    for (int chunk = 0; chunk < Building::kChunks; ++chunk)
        wanted += g.level().building.boxes(chunk).size();
    CHECK(boxes == wanted, "%zu boxes, not %zu", boxes, wanted);
    g.frame(300);
    // The marks of the bullets stay longer.
    std::size_t pieces = 0;
    for (std::size_t const id : g.reg.get_components<Lifetime>().used_indices())
        pieces += g.reg.get_components<physics::RigidBody3D>().contains(g.reg.entity_from_index(id));
    CHECK(pieces == 0, "%zu pieces stay", pieces);
}

// The windows of the building, whatever is on their other side.
void test_windows(Game& g)
{
    Building const& building = g.level().building;
    int climbed = 0;
    int refused = 0;
    for (int line = 0; line < kBlocks.x * kBlocks.y * 2 && climbed < 25; ++line) {
        bool const along_x = line % 2 == 0;
        glm::ivec3 const middle{ line / 2 % kBlocks.x, line / 2 / kBlocks.x, 0 };
        if (middle[along_x ? 0 : 1] % kCell != kCell / 2 || middle[along_x ? 1 : 0] % kCell != 0)
            continue;
        bool window = true;
        for (int i = -2; i <= 2; ++i)
            for (int const z : { kWindowFrom - 1, kWindowFrom, kDoorHeight - 1, kDoorHeight })
                window = window && (building.at(middle + (along_x ? glm::ivec3{ i, 0, z } : glm::ivec3{ 0, i, z })) == Material::None) == (z >= kWindowFrom && z < kDoorHeight);
        if (!window)
            continue;
        for (float const side : { -1.0f, 1.0f }) {
            glm::vec3 const way = (along_x ? glm::vec3{ 0, 1, 0 } : glm::vec3{ 1, 0, 0 }) * side;
            // Not quite in the middle, nor quite facing it.
            glm::vec3 const aside(-way.y, way.x, 0.0f);
            glm::vec3 const feet = on_floor(middle) - way * 65.0f + aside * 22.0f;
            if (!g.free_at(feet))
                continue;
            g.player<ecs::Transform>().teleport(feet);
            g.player<physics::RigidBody3D>().linear_velocity = {};
            g.look_at(g.eye() + way * 100.0f + aside * 20.0f);
            g.frame(3);
            if (!g.player<Soldier>().can_climb) {
                ++refused;
                continue;
            }
            g.hold(controls::kJump, 1);
            g.frame(90);
            glm::vec3 const now = g.player<ecs::Transform>().get_local_position();
            CHECK(glm::dot(now - on_floor(middle), way) > 25.0f, "back at %.0f %.0f", static_cast<double>(now.x), static_cast<double>(now.y));
            CHECK(now.z > -2.0f && building.empty(now + glm::vec3(-18.0f, -18.0f, 8.0f), now + glm::vec3(18.0f, 18.0f, 100.0f)),
                "stuck at %.0f %.0f %.0f", static_cast<double>(now.x), static_cast<double>(now.y), static_cast<double>(now.z));
            ++climbed;
        }
    }
    CHECK(climbed >= 10 && refused * 3 < climbed, "%d climbed, %d refused", climbed, refused);
}

void test_enemies(Game& g)
{
    // Alone with one of them, the others being out.
    auto const targets = g.targets();
    ecs::entity const robot = targets[0];
    for (ecs::entity const other : targets)
        g.target(other).down = other != robot;
    auto const transform = [&g, robot]() -> ecs::Transform& { return *g.reg.get_components<ecs::Transform>()[robot]; };
    glm::vec3 const own = transform().get_local_position();
    glm::vec3 side(0.0f);
    for (int i = 0; i < 16 && side == glm::vec3(0.0f); ++i) {
        glm::vec3 const way(std::cos(static_cast<float>(i) * 0.3927f), std::sin(static_cast<float>(i) * 0.3927f), 0.0f);
        if (!g.level().building.trace(own + glm::vec3(0.0f, 0.0f, 30.0f), way, 300.0f)
            && !g.level().building.trace(own + glm::vec3(0.0f, 0.0f, kEyeHeight), way, 300.0f)
            && !g.resource<physics::PhysicsWorld3D>().raycast(own + glm::vec3(0.0f, 0.0f, 60.0f), way, 300.0f, channel::kShot, true))
            side = way;
    }
    CHECK(side != glm::vec3(0.0f), "nowhere to stand");
    auto const face = [&](glm::vec3 way) {
        transform().set_local_rotation(glm::angleAxis(std::atan2(way.y, way.x) + 1.5708f, glm::vec3(0.0f, 0.0f, 1.0f)));
        g.target(robot) = Target{ .stays = true };
        g.player<Health>() = Health{};
        g.player<ecs::Transform>().teleport(own + side * 250.0f);
        g.player<physics::RigidBody3D>().linear_velocity = {};
    };

    // Behind its back, still: it knows nothing. Then a shot in the air.
    face(-side);
    g.frame(120);
    CHECK(g.player<Health>().left == 100.0f && g.target(robot).alarm == 0.0f, "it sees behind its back");
    g.look_at(g.eye() + side * 10.0f + glm::vec3(0.0f, 0.0f, 100.0f));
    g.hold(controls::kFire, 1);
    g.frame(90);
    glm::vec3 const forward = transform().get_local_rotation() * glm::vec3(0.0f, -1.0f, 0.0f);
    CHECK(glm::dot(forward, side) > 0.95f, "it didn't turn to the shot: %.2f", static_cast<double>(glm::dot(forward, side)));

    // Its arm points at the player.
    auto const bone = [&](char const *name) {
        auto const at = anim::bone_placement(*g.reg.get_components<components3d::Pose>()[robot],
            *g.reg.get_components<components3d::MeshRenderer>()[robot], *g.reg.get_components<ecs::GlobalTransform>()[robot], name);
        return at ? glm::vec3((*at)[3]) : glm::vec3(0.0f);
    };
    glm::vec3 const points = glm::normalize(bone("LowerArm.R") - bone("UpperArm.R"));
    CHECK(glm::dot(points, side) > 0.7f, "its arm points to %.2f %.2f %.2f, not %.2f %.2f", static_cast<double>(points.x),
        static_cast<double>(points.y), static_cast<double>(points.z), static_cast<double>(side.x), static_cast<double>(side.y));

    // Seen: time to react, then hurt, then down.
    face(side);
    g.frame(25);
    CHECK(g.player<Health>().left == 100.0f, "shot at once");
    g.frame(240);
    CHECK(g.player<Health>().left < 100.0f, "never hit in 4 seconds");
    // Told where from: the robot.
    glm::vec2 const from = glm::normalize(glm::vec2(g.level().hud.hurt_from - g.player<ecs::Transform>().get_local_position()));
    CHECK(g.level().hud.hurt > 0.0f && glm::dot(from, -glm::normalize(glm::vec2(side))) > 0.9f, "hurt from %.2f %.2f", static_cast<double>(from.x), static_cast<double>(from.y));
    for (int i = 0; i < 30 && !g.level().lost; ++i)
        g.frame(60);
    CHECK(g.level().lost && g.player<Health>().left == 0.0f, "still up, at %.0f", static_cast<double>(g.player<Health>().left));
    g.frame(2);
    CHECK(g.resource<ui::Values>().text("banner").starts_with("Tu es"), "the end isn't told");
    glm::vec3 const fell = g.player<ecs::Transform>().get_local_position();
    int const shots = g.level().shots;
    g.hold(controls::kForward | controls::kFire, 30);
    CHECK(glm::distance(fell, g.player<ecs::Transform>().get_local_position()) < 5.0f && g.level().shots == shots, "it still plays");

    g.tap(KeyCode::B);
    g.frame(3);
    CHECK(!g.level().lost && g.player<Health>().left == 100.0f, "not up again");

    // Through a hard wall, nothing.
    auto const wall = find_wall(g, Material::Hard);
    CHECK(wall, "no hard wall");
    if (wall) {
        for (ecs::entity const other : g.targets())
            g.target(other).down = true;
        ecs::entity const one = g.targets()[0];
        g.target(one).down = false;
        g.player<ecs::Transform>().teleport(wall->feet);
        g.reg.get_components<ecs::Transform>()[one]->teleport(wall->feet - wall->hit.normal * 220.0f);
        g.target(one).alarm = 100.0f;
        g.target(one).watched = wall->feet;
        g.frame(240);
        CHECK(g.player<Health>().left == 100.0f && g.target(one).seen == 0.0f, "it sees through the wall");
    }
}

void test_stealth(Game& g)
{
    auto const targets = g.targets();
    for (ecs::entity const other : targets)
        g.target(other).down = true;
    auto const body = [&g](ecs::entity robot) -> ecs::Transform& { return *g.reg.get_components<ecs::Transform>()[robot]; };
    auto const face = [&](ecs::entity robot, glm::vec3 way) {
        body(robot).set_local_rotation(glm::angleAxis(std::atan2(way.y, way.x) + 1.5708f, glm::vec3(0.0f, 0.0f, 1.0f)));
        g.target(robot) = Target{ .stays = true };
    };

    // Crouched: lower, slower, and up again.
    glm::vec3 start = cell_center({ g.level().building.entrance(), 0 });
    start.y = 1500.0f;
    g.player<ecs::Transform>().teleport(start);
    g.hold(controls::kCrouch | controls::kForward, 30);
    float const walked = glm::distance(start, g.player<ecs::Transform>().get_local_position());
    CHECK(walked > 40.0f && walked < 100.0f, "%.0f in half a second", static_cast<double>(walked));
    g.input().buttons = controls::kCrouch;
    g.frame(20);
    CHECK(g.player<Stance>().crouch == 1.0f && g.player<physics::Collider3D>().half_height < 60.0f, "not crouched");
    CHECK(std::abs(g.player<ecs::Transform>().get_local_position().z) < 2.0f, "not on the ground");
    // Under something, it stays down.
    glm::vec3 const feet = g.player<ecs::Transform>().get_local_position();
    for (int i = 0; i < 25; ++i)
        g.level().building.set({ 38 + i % 5, 68 + i / 5, 5 }, Material::Hard);
    for (int i = 0; i < 25; ++i)
        for (int z = 0; z < 5; ++z)
            g.level().building.set({ 38 + i % 5, 68 + i / 5, z }, Material::None);
    g.player<ecs::Transform>().teleport(on_floor({ 40, 70 }));
    g.hold(0, 30);
    CHECK(g.player<Stance>().crouch > 0.9f, "up through what is above");
    g.player<ecs::Transform>().teleport(feet);
    g.frame(30);
    CHECK(g.player<Stance>().crouch == 0.0f, "still down");

    // Out in the open, a counter between the two: seen standing, not crouched.
    ecs::entity const robot = targets[0];
    glm::vec3 const spot(0.0f, -1012.5f, 0.0f);
    for (int y = kBlocks.y - 57; y < kBlocks.y - 23; ++y)
        for (int x = kBlocks.x / 2 - 8; x < kBlocks.x / 2 + 10; ++x)
            for (int z = 0; z < kBlocks.z; ++z)
                g.level().building.set({ x, y, z }, y == kBlocks.y - 39 && z < 4 ? Material::Metal : Material::None);
    for (std::size_t const id : g.reg.get_components<physics::RigidBody3D>().used_indices())
        if (g.reg.entity_from_index(id) != g.level().player)
            g.reg.get_components<ecs::Transform>()[id]->teleport({ 0.0f, 6000.0f + static_cast<float>(id) * 100.0f, 0.0f });
    glm::vec3 const behind = spot + glm::vec3(0.0f, 90.0f, 0.0f);
    body(robot).teleport(spot - glm::vec3(0.0f, 300.0f, 0.0f));
    face(robot, { 0.0f, 1.0f, 0.0f });
    g.player<Health>() = Health{};
    g.player<ecs::Transform>().teleport(behind);
    g.player<Stance>().crouch = 1.0f;
    g.hold(controls::kCrouch, 180);
    CHECK(g.target(robot).alarm == 0.0f && g.player<Soldier>().stealth == Soldier::Stealth::Hidden, "seen behind the counter");
    g.frame(180);
    CHECK(g.target(robot).alarm > 0.0f && g.player<Soldier>().stealth != Soldier::Stealth::Hidden, "not seen standing");

    // Behind a post, leaning: the head shows, and not on the other side.
    for (int x = kBlocks.x / 2 - 8; x < kBlocks.x / 2 + 10; ++x)
        for (int z = 0; z < kBlocks.z; ++z)
            g.level().building.set({ x, kBlocks.y - 39, z }, x >= kBlocks.x / 2 - 4 && x <= kBlocks.x / 2 ? Material::Metal : Material::None);
    g.player<Health>() = Health{};
    glm::vec3 const post = glm::vec3(on_floor({ kBlocks.x / 2, kBlocks.y - 39 }).x - 25.0f, behind.y, 0.0f);
    g.player<ecs::Transform>().teleport(post);
    g.look_at(g.eye() + glm::vec3(0.0f, -100.0f, 0.0f));
    glm::vec3 const right = glm::vec3(1.0f, 0.0f, 0.0f)
        * (controls::look_direction(g.input()).y < 0.0f ? 1.0f : -1.0f);
    for (std::uint32_t const way : { controls::kLeanLeft, controls::kLeanRight }) {
        face(robot, { 0.0f, 1.0f, 0.0f });
        g.player<Health>() = Health{};
        g.frame(60);
        CHECK(g.target(robot).noticed == 0.0f && g.player<Stance>().lean == 0.0f, "seen behind the post");
        g.input().buttons = way;
        g.frame(40);
        glm::vec3 const view = g.reg.get_components<ecs::Transform>()[g.level().view]->get_local_position();
        CHECK(std::abs(view.x - right.x * (way == controls::kLeanRight ? 40.0f : -40.0f)) < 0.5f && view.z < kEyeHeight - 10.0f,
            "its eyes at %.0f, %.0f up", static_cast<double>(view.x), static_cast<double>(view.z));
        // The view and the weapon turn as one: the sights stay in line.
        Level& level = g.level();
        auto const& camera = *g.reg.get_components<components3d::Camera>()[level.view];
        glm::quat const turned = g.reg.get_components<ecs::DrawnRotation>()[level.view]->rotation;
        glm::vec3 const above = renderer::camera_view(camera, ecs::GlobalTransform{ .matrix = glm::mat4_cast(turned) }, 1280.0f, 720.0f).up;
        CHECK(camera.roll * view.x * right.x > 0.0f, "the view goes to %.0f and turns by %.0f", static_cast<double>(view.x), static_cast<double>(camera.roll));
        CHECK(glm::distance(turned * glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(above.x, above.z, above.y)) < 0.01f, "the weapon turns another way");
        CHECK((g.target(robot).noticed > 0.0f || g.target(robot).alarm > 0.0f) == (view.x > 0.0f), "leaning to %.0f", static_cast<double>(view.x));
        // Held, it stays; let go, it stands back up.
        g.frame(60);
        CHECK(g.player<Stance>().lean * (way == controls::kLeanRight ? 1.0f : -1.0f) > 0.9f, "it stands back up with the key held");
        g.input().buttons = 0;
        g.frame(30);
        CHECK(g.player<Stance>().lean == 0.0f, "it still leans, the key let go");
    }
    // Nor into a crate: the head stops short of it, as of a wall.
    ecs::Transform placed;
    placed.set_local_position(post + right * 70.0f);
    physics::Collider3D box = physics::Collider3D::box({ 20.0f, 20.0f, 100.0f });
    box.offset = { 0.0f, 0.0f, 100.0f };
    box.channels = channel::kSolid | channel::kShot;
    ecs::entity const crate = g.reg.create_entity(std::move(placed), std::move(box));
    g.input().buttons = controls::kLeanRight;
    g.frame(40);
    float const beside = g.reg.get_components<ecs::Transform>()[g.level().view]->get_local_position().x * right.x;
    CHECK(beside > 20.0f && beside < 35.0f, "its eyes %.0f to the side, the crate at 50", static_cast<double>(beside));
    g.input().buttons = 0;
    g.reg.delete_entity(crate);
    g.frame(30);
    for (int x = kBlocks.x / 2 - 8; x < kBlocks.x / 2 + 10; ++x)
        for (int z = 0; z < kBlocks.z; ++z)
            g.level().building.set({ x, kBlocks.y - 39, z }, Material::None);

    // From behind: running is heard, sneaking isn't, and ends without a noise.
    glm::vec3 const open = spot - glm::vec3(0.0f, 100.0f, 0.0f);
    auto const come = [&](std::uint32_t buttons, int frames) {
        body(robot).teleport(open - glm::vec3(0.0f, 280.0f, 0.0f));
        face(robot, { 0.0f, -1.0f, 0.0f });
        g.player<Health>() = Health{};
        g.player<ecs::Transform>().teleport(open);
        g.player<physics::RigidBody3D>().linear_velocity = {};
        g.look_at(open + glm::vec3(0.0f, -280.0f, 100.0f));
        g.frame(2);
        g.target(robot).alarm = 0.0f;
        g.hold(buttons | controls::kForward, frames);
    };
    come(0, 30);
    CHECK(g.target(robot).alarm > 0.0f, "deaf");
    come(controls::kCrouch, 70);
    CHECK(g.target(robot).alarm == 0.0f && g.player<Soldier>().can_take_down, "heard, or too far");
    int const before = g.level().targets_down;
    g.hold(controls::kCrouch | controls::kMelee, 1);
    CHECK(g.target(robot).down && g.level().targets_down == before + 1 && g.level().shots == 0, "not taken down");
}

// They go around, by the doors, and come to a noise.
void test_moves(Game& g)
{
    Building const& building = g.level().building;
    auto const targets = g.targets();
    auto const place = [&g](ecs::entity robot) { return glm::vec2(g.reg.get_components<ecs::Transform>()[robot]->get_local_position()); };
    std::vector<glm::vec2> start, last;
    for (ecs::entity const robot : targets) {
        start.push_back(place(robot));
        last.push_back(start.back());
    }
    // Outside, far from it all.
    g.player<ecs::Transform>().teleport({ 0.0f, 5000.0f, 0.0f });
    std::vector<float> went(targets.size(), 0.0f);
    float fastest = 0.0f;
    int walled = 0;
    auto const follow = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            g.frame();
            for (std::size_t k = 0; k < targets.size(); ++k) {
                glm::vec2 const now = place(targets[k]);
                fastest = std::max(fastest, glm::distance(now, last[k]) * 60.0f);
                went[k] = std::max(went[k], glm::distance(now, start[k]));
                glm::vec3 const feet = g.reg.get_components<ecs::Transform>()[targets[k]]->get_local_position();
                walled += !building.stairs_under(feet) && !building.empty(feet + glm::vec3(-20.0f, -20.0f, 5.0f), feet + glm::vec3(20.0f, 20.0f, 180.0f));
                last[k] = now;
            }
        }
    };
    follow(60 * 25);
    int gone = 0;
    for (std::size_t k = 0; k < targets.size(); ++k) {
        gone += went[k] > 200.0f;
        CHECK(!g.target(targets[k]).stays || went[k] == 0.0f, "one that stays went %.0f", static_cast<double>(went[k]));
    }
    CHECK(gone >= 3, "%d of %zu went somewhere", gone, targets.size());
    CHECK(fastest < 250.0f, "they run, at %.0f", static_cast<double>(fastest));
    CHECK(walled == 0, "%d times in a wall", walled);

    // Not two of them in the same place, and most watch a door from its side.
    int together = 0;
    int holding = 0;
    for (std::size_t k = 0; k < targets.size(); ++k) {
        Target const& robot = g.target(targets[k]);
        holding += robot.holds && robot.path.empty();
        for (std::size_t other = 0; other < k; ++other)
            together += robot.path.empty() && g.target(targets[other]).path.empty()
                && glm::distance(g.reg.get_components<ecs::Transform>()[targets[k]]->get_local_position(), g.reg.get_components<ecs::Transform>()[targets[other]]->get_local_position()) < 200.0f;
    }
    CHECK(together == 0 && holding * 2 > static_cast<int>(targets.size()), "%d side by side, %d of %zu hold an angle", together, holding, targets.size());

    // A noise in another room: some come, by the doors, at a run, then calm down.
    std::size_t caller = 0;
    while (caller < targets.size() && g.target(targets[caller]).stays)
        ++caller;
    glm::vec2 noise = last[caller];
    float closest = 1e6f;
    for (Building::Place const& there : building.targets())
        if (float const away = glm::distance(glm::vec2(on_floor(there.block)), last[caller]); there.storey == 0 && away > 700.0f && away < closest) {
            closest = away;
            noise = glm::vec2(on_floor(there.block));
        }
    CHECK(noise != last[caller], "no other room");
    fastest = 0.0f;
    g.level().noises.push_back({ glm::vec3(noise, 100.0f), std::max(1500.0f, closest + 400.0f) });
    float nearest = 1e6f;
    int hunting = 0;
    int leading = 0;
    int crowd = 0;
    for (int i = 0; i < 25 && nearest > 100.0f; ++i) {
        follow(60);
        int now = 0;
        for (std::size_t k = 0; k < targets.size(); ++k)
            if (g.target(targets[k]).hunts) {
                nearest = std::min(nearest, glm::distance(last[k], noise));
                ++now;
            }
        hunting = std::max(hunting, now);
        int leads = 0;
        int close = 0;
        for (std::size_t k = 0; k < targets.size(); ++k) {
            leads += g.target(targets[k]).leads;
            close += g.target(targets[k]).path.empty() && glm::distance(last[k], noise) < 190.0f && g.reg.get_components<ecs::Transform>()[targets[k]]->get_local_position().z < 100.0f;
        }
        leading = std::max(leading, leads);
        crowd = std::max(crowd, close);
    }
    CHECK(hunting >= 1 && hunting <= 3 && nearest < 150.0f, "%d came, to %.0f", hunting, static_cast<double>(nearest));
    CHECK(leading == 1 && crowd <= 1, "%d lead, %d around it", leading, crowd);
    CHECK(fastest > 250.0f && fastest < 420.0f, "at %.0f", static_cast<double>(fastest));
    CHECK(walled == 0, "%d times in a wall", walled);
    // Those of another storey have a long way.
    for (int i = 0; i < 45 && std::ranges::any_of(targets, [&g](ecs::entity robot) { return g.target(robot).alarm > 0.0f || g.target(robot).hunts; }); ++i)
        follow(60);
    for (ecs::entity const robot : targets)
        CHECK(!g.target(robot).hunts && g.target(robot).alarm == 0.0f, "it still looks for somebody");

    // Hit in the legs, it goes nowhere any more; then it falls.
    g.target(targets[caller]).crippled = true;
    glm::vec2 const hurt = place(targets[caller]);
    follow(60 * 5);
    CHECK(place(targets[caller]) == hurt, "it walks");
}

// Up to the last storey and back, by the stairs; a robot too.
void test_stairs(Game& g)
{
    Building const& building = g.level().building;
    CHECK(building.storeys() >= 2 && !building.stairs().empty(), "no stairs");
    auto const body = [&g]() -> ecs::Transform& { return g.player<ecs::Transform>(); };
    for (Building::Stairs const& stairs : building.stairs()) {
        int const across = 1 - stairs.along;
        // `away` from the foot of the stairs, over the flight up or the other.
        auto const point = [&](float away, bool up, float z) {
            glm::vec3 at = block_corner({ stairs.low, 0 });
            at[stairs.along] += stairs.way > 0 ? away : static_cast<float>(stairs.high[stairs.along] - stairs.low[stairs.along]) * kBlock - away;
            at[across] += up ? 87.5f : 287.5f;
            at.z = z;
            return at;
        };
        float steepest = 0.0f;
        float off = 0.0f;
        auto const walk_to = [&](glm::vec3 to, std::uint32_t buttons) {
            for (int i = 0; i < 400 && glm::distance(glm::vec2(body().get_local_position()), glm::vec2(to)) > 12.0f; ++i) {
                glm::vec3 const was = body().get_local_position();
                g.look_at(glm::vec3(glm::vec2(to), g.eye().z));
                g.input().buttons = controls::kForward | buttons;
                g.frame();
                glm::vec3 const now = body().get_local_position();
                steepest = std::max(steepest, std::abs(now.z - was.z));
                if (auto const height = building.stairs_under(now))
                    off = std::max(off, std::abs(*height - now.z));
            }
            g.input().buttons = 0;
        };
        for (std::uint32_t const buttons : { 0u, static_cast<std::uint32_t>(controls::kSprint) }) {
            body().teleport(point(-60.0f, true, 0.0f));
            g.player<physics::RigidBody3D>().linear_velocity = {};
            g.frame(5);
            for (int storey = 0; storey + 1 < building.storeys(); ++storey) {
                float const base = static_cast<float>(storey) * kStoreyHeight;
                walk_to(point(425.0f, true, 0.0f), buttons);
                CHECK(std::abs(body().get_local_position().z - base - 175.0f) < 8.0f, "the landing at %.0f", static_cast<double>(body().get_local_position().z));
                walk_to(point(425.0f, false, 0.0f), buttons);
                walk_to(point(-60.0f, false, 0.0f), buttons);
                g.frame(20);
                CHECK(std::abs(body().get_local_position().z - base - kStoreyHeight) < 3.0f, "storey %d at %.0f", storey + 1, static_cast<double>(body().get_local_position().z));
                walk_to(point(-60.0f, true, 0.0f), buttons);
            }
            for (int storey = building.storeys() - 1; storey > 0; --storey) {
                walk_to(point(-60.0f, false, 0.0f), buttons);
                walk_to(point(425.0f, false, 0.0f), buttons);
                walk_to(point(425.0f, true, 0.0f), buttons);
                walk_to(point(-60.0f, true, 0.0f), buttons);
            }
            g.frame(20);
            CHECK(std::abs(body().get_local_position().z) < 3.0f, "back down at %.0f", static_cast<double>(body().get_local_position().z));
        }
        CHECK(steepest < 9.0f && off < 12.0f, "a step of %.1f, %.1f off the stairs", static_cast<double>(steepest), static_cast<double>(off));

        // Still, one stays there; jumping, one comes back.
        body().teleport(point(175.0f, true, 90.0f));
        g.player<physics::RigidBody3D>().linear_velocity = {};
        g.frame(30);
        glm::vec3 const stood = body().get_local_position();
        g.frame(120);
        CHECK(glm::distance(stood, body().get_local_position()) < 1.0f, "it slides by %.1f", static_cast<double>(glm::distance(stood, body().get_local_position())));
        g.hold(controls::kJump, 1);
        g.frame(8);
        CHECK(body().get_local_position().z > stood.z + 20.0f, "no jump");
        g.frame(60);
        CHECK(glm::distance(stood, body().get_local_position()) < 3.0f, "it falls to %.0f", static_cast<double>(body().get_local_position().z));
    }

    // Something heard above: one comes up for it.
    glm::vec3 const above = on_floor(building.targets().back().block, building.targets().back().storey);
    body().teleport({ 0.0f, 5000.0f, 0.0f });
    auto const robots = g.targets();
    ecs::entity const robot = robots.front();
    for (ecs::entity const other : robots)
        g.target(other).down = other != robot;
    g.target(robot).stays = false;
    g.target(robot).alarm = 6.0f;
    g.target(robot).watched = above;
    glm::vec3 at{ 0.0f };
    float step = 0.0f;
    for (int i = 0; i < 60 * 60 && glm::distance(at, above) > 120.0f; ++i) {
        glm::vec3 const was = g.reg.get_components<ecs::Transform>()[robot]->get_local_position();
        g.frame();
        at = g.reg.get_components<ecs::Transform>()[robot]->get_local_position();
        step = std::max(step, std::abs(at.z - was.z));
    }
    CHECK(above.z > 300.0f && glm::distance(at, above) <= 120.0f && step < 15.0f, "it goes to %.0f %.0f %.0f, by steps of %.1f", static_cast<double>(at.x), static_cast<double>(at.y),
        static_cast<double>(at.z), static_cast<double>(step));
}

// Boards one shoots and sees through, a trapdoor one falls through.
void test_floors(Game& g)
{
    Building& building = g.level().building;
    glm::vec3 const up{ 0.0f, 0.0f, 1.0f };
    CHECK(!building.trapdoors().empty(), "no trapdoor");
    if (building.trapdoors().empty())
        return;
    glm::ivec3 const trapdoor = building.trapdoors().front();
    glm::ivec3 const middle = trapdoor + glm::ivec3{ kTrapdoor / 2, kTrapdoor / 2, 0 };
    int const z = trapdoor.z * kStorey - 1;
    glm::vec3 const over = on_floor(glm::ivec2(middle), trapdoor.z);
    auto const feet = [&g] { return g.player<ecs::Transform>().get_local_position(); };
    auto const stand = [&](glm::vec3 at) {
        g.player<ecs::Transform>().teleport(at);
        g.player<physics::RigidBody3D>().linear_velocity = {};
        g.player<Weapon>() = Weapon{ .aim = 1.0f };
        g.frame(20);
    };
    auto const robots = g.targets();
    for (ecs::entity const robot : robots)
        g.target(robot).down = true;

    // Boards away from it, with room to walk around.
    auto const wide = [&](glm::ivec3 spot) {
        for (int away = -4; away <= 4; ++away)
            if (!building.walkable(spot + glm::ivec3{ away, 0, 0 }) || !building.walkable(spot + glm::ivec3{ 0, away, 0 }))
                return false;
        return true;
    };
    std::optional<glm::ivec3> board;
    for (int y = 0; y < kBlocks.y && !board; ++y)
        for (int x = 0; x < kBlocks.x && !board; ++x)
            if (glm::ivec3 const spot{ x, y, trapdoor.z }; building.at({ x, y, z }) == Material::Floor && wide(spot) && building.walkable(spot - glm::ivec3{ 0, 0, 1 })
                && std::max(std::abs(x - middle.x), std::abs(y - middle.y)) > 7)
                board = glm::ivec3{ x, y, z };
    CHECK(board.has_value(), "no boards");
    if (board) {
        glm::vec3 const there = on_floor(glm::ivec2(*board), trapdoor.z);
        // Four bullets straight down, a robot under: the next ones reach it.
        ecs::entity const robot = robots.front();
        g.target(robot).down = false;
        g.target(robot).stays = true;
        g.reg.get_components<ecs::Transform>()[robot]->teleport(there - glm::vec3(0.0f, 0.0f, kStoreyHeight));
        stand(there);
        float const health = g.target(robot).health;
        for (int i = 0; i < 8; ++i) {
            g.look_at(block_center(*board));
            g.hold(controls::kFire | controls::kAim, 1);
            g.frame(8);
        }
        CHECK(building.at(*board) == Material::None, "the board holds");
        CHECK(g.target(robot).down || g.target(robot).health < health, "nothing goes through");
        CHECK(std::abs(feet().z - there.z) < 16.0f, "it fell to %.0f", static_cast<double>(feet().z));

        // A charge there: one still walks on the beams.
        g.target(robot).down = true;
        stand(there);
        g.look_at(block_center(*board) + glm::vec3(kBlock * 1.0f, 0.0f, 0.0f));
        g.hold(controls::kCharge, 1);
        CHECK(g.count<Charge>() == 1, "no charge on a floor");
        int const gone = static_cast<int>(building.breach(*board, up).size());
        g.frame(100);
        CHECK(gone > 0 && g.count<Charge>() == 0, "it didn't blow");
        CHECK(std::abs(feet().z - there.z) < 16.0f, "through the beams to %.0f", static_cast<double>(feet().z));
        float lowest = 0.0f;
        for (float const yaw : { 0.0f, 1.57f, 3.14f, 4.71f }) {
            stand(there + up);
            glm::vec3 const from = feet();
            g.input().axes[controls::kYawAxis] = yaw;
            g.input().buttons = controls::kForward;
            for (int i = 0; i < 25; ++i) {
                g.frame();
                lowest = std::min(lowest, feet().z - there.z);
            }
            g.input().buttons = 0;
            CHECK(glm::distance(glm::vec2(from), glm::vec2(feet())) > 60.0f, "stuck between the beams, %.0f to %.2f, from %.0f %.0f", static_cast<double>(glm::distance(from, feet())), static_cast<double>(yaw), static_cast<double>(from.x), static_cast<double>(from.y));
        }
        CHECK(lowest > -16.0f, "it falls by %.0f", static_cast<double>(-lowest));
    }

    // The trapdoor, with a robot on it and the player.
    ecs::entity const robot = robots.back();
    g.target(robot).down = false;
    g.target(robot).stays = true;
    g.reg.get_components<ecs::Transform>()[robot]->teleport(over + glm::vec3(30.0f, 30.0f, 0.0f));
    stand(over - glm::vec3(20.0f, 20.0f, 0.0f));
    g.target(robot).cooldown = 1e6f;
    CHECK(std::abs(feet().z - over.z) < 3.0f, "not on it: %.0f", static_cast<double>(feet().z));
    g.look_at(over - glm::vec3(20.0f, 20.0f, 0.0f) + glm::vec3(5.0f, 0.0f, 0.0f));
    g.hold(controls::kCharge, 1);
    CHECK(g.count<Charge>() == 1, "no charge on a trapdoor");
    g.frame(100);
    CHECK(building.at({ glm::ivec2(middle), z }) == Material::None, "still there");
    g.frame(80);
    CHECK(std::abs(feet().z - over.z + kStoreyHeight) < 3.0f, "it stays at %.0f", static_cast<double>(feet().z));
    float const robot_at = g.reg.get_components<ecs::Transform>()[robot]->get_local_position().z;
    CHECK(std::abs(robot_at - over.z + kStoreyHeight) < 1.0f, "the robot stays at %.0f", static_cast<double>(robot_at));

    // From under, with a charge on the ceiling.
    if (building.trapdoors().size() > 1) {
        glm::ivec3 const other = building.trapdoors().back();
        glm::vec3 const under = on_floor(glm::ivec2(other) + kTrapdoor / 2, other.z - 1);
        stand(under);
        g.look_at(under + glm::vec3(5.0f, 0.0f, kStoreyHeight));
        g.hold(controls::kCharge, 1);
        CHECK(g.count<Charge>() == 1, "no charge under a trapdoor");
        g.frame(100);
        CHECK(building.at({ glm::ivec2(other), other.z * kStorey - 1 }) == Material::None, "still there from under");
    }
}

// Over a real socket and a bad network: a dedicated server, this client, and
// one that joins later, each in its process.
struct Libraries {
    char const *game;
    char const *systems;
    std::vector<std::string> plugins;
};
// One tick at a time, at the real pace.
// The front in brick, around the way in: on both sides, for something that
// breaks to be in sight.
void lay_bricks(Building& building)
{
    for (int x = building.entrance() * kCell - kCell; x < (building.entrance() + 2) * kCell; ++x)
        for (int z = 0; z < kStorey - 1; ++z)
            if (glm::ivec3 const block{ x, kBlocks.y - 1, z }; building.at(block) != Material::None)
                building.set(block, Material::Soft);
}

template<typename Each>
void play(Game& g, double seconds, Each each)
{
    auto next = std::chrono::steady_clock::now();
    for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) {
        next += std::chrono::microseconds(16667);
        each(i);
        g.frame();
        std::this_thread::sleep_until(next);
    }
}
std::size_t standing(Building const& building)
{
    std::size_t count = 0;
    for (int z = 0; z < kBlocks.z; ++z)
        for (int y = 0; y < kBlocks.y; ++y)
            for (int x = 0; x < kBlocks.x; ++x)
                count += building.at({ x, y, z }) != Material::None;
    return count;
}

// Says goodbye, and lets the socket's thread send it.
void leave(Game& g)
{
    g.reg.run_shutdown_systems();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

int serve(Libraries const& libraries, std::string const& port)
{
    Game g(libraries.game, libraries.systems, libraries.plugins, { "--seed=7", "--server=" + port }, true);
    CHECK(g.count<Soldier>() == 0 && g.count<Target>() >= 5, "the server plays");
    lay_bricks(g.level().building);
    g.disarm();
    play(g, 11.0, [&](int i) {
        // It goes somewhere, for those who joined to see.
        if (i == 60 * 2)
            for (ecs::entity const robot : g.targets()) {
                g.target(robot).stays = false;
                g.target(robot).rest = 0.0f;
            }
        if (i == 60 * 5)
            g.target(g.targets()[0]).down = true;
        if (i == 60 * 9)
            g.tap(KeyCode::B);
    });
    return g_failures;
}

// By the one who is there from the start.
constexpr Style kWorn{ 3, 2, 4, { 0, 1, 2, 2, 1 } };

int join_late(Libraries const& libraries, std::string const& address)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(5000));
    Game g(libraries.game, libraries.systems, libraries.plugins, { address });
    play(g, 3.0, [](int) {});
    CHECK(g.level().round == 1, "round %u", g.level().round);
    CHECK(standing(g.level().building) < standing(Building(7)), "it doesn't know what broke");
    CHECK(g.count<Soldier>() == 2, "%zu players", g.count<Soldier>());
    auto& soldiers = g.reg.get_components<Soldier>();
    CHECK(std::ranges::any_of(soldiers.used_indices(), [&](std::size_t id) { return soldiers[id]->state.style == kWorn; }), "the other one isn't dressed as it chose");
    leave(g);
    return g_failures;
}

void test_net(Libraries const& libraries)
{
    std::string const port = std::to_string(20000 + getpid() % 20000);
    std::string const address = "--connect=127.0.0.1:" + port;
    std::vector<pid_t> others;
    for (int const which : { 0, 1 }) {
        std::fflush(stdout);
        pid_t const child = fork();
        if (child == 0) {
            int const failures = which == 0 ? serve(libraries, port) : join_late(libraries, address);
            std::fflush(stdout);
            _exit(failures != 0);
        }
        others.push_back(child);
    }
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        Game g(libraries.game, libraries.systems, libraries.plugins, { address, "--net-latency=40", "--net-jitter=8", "--net-loss=5" });
        CHECK(g.level().round == 0 && g.count<Target>() == 0, "it plays alone");
        g.level().style = kWorn;
        play(g, 1.5, [](int) {});
        CHECK(g.level().round == 1 && g.level().seed == 7, "round %u, seed %u", g.level().round, g.level().seed);
        CHECK(g.level().targets >= 5 && g.count<Target>() == static_cast<std::size_t>(g.level().targets), "%zu robots of %d", g.count<Target>(), g.level().targets);
        CHECK(standing(g.level().building) == standing(Building(7)), "another building");
        for (ecs::entity const target : g.targets())
            CHECK(g.reg.get_components<components3d::MeshRenderer>().contains(target), "a robot isn't seen");
        CHECK(g.count<HeldWeapon>() == g.count<Target>(), "%zu weapons in hand", g.count<HeldWeapon>());
        std::vector<glm::vec3> stood;
        for (ecs::entity const target : g.targets())
            stood.push_back(g.reg.get_components<ecs::Transform>()[target]->get_local_position());

        auto const position = [&] { return g.player<ecs::Transform>().get_local_position(); };
        auto const off = [&] { return glm::distance(position(), g.player<Soldier>().state.position); };
        // It moves at once, without waiting for the server, and goes evenly.
        glm::vec3 const start = position();
        glm::vec3 last = start;
        float most = 0.0f;
        bool at_once = false;
        g.input().buttons = controls::kRight;
        play(g, 1.0, [&](int i) {
            if (i == 4)
                at_once = glm::distance(position(), start) > 8.0f;
            most = std::max(most, glm::distance(position(), last));
            last = position();
        });
        g.input().buttons = 0;
        CHECK(at_once, "it waits for the server");
        CHECK(glm::distance(position(), start) > 300.0f, "it went %.0f", static_cast<double>(glm::distance(position(), start)));
        CHECK(most < 12.0f, "a jump of %.1f", static_cast<double>(most));
        play(g, 0.6, [](int) {});
        CHECK(off() < 2.0f, "%.1f from where the server has it", static_cast<double>(off()));

        // What it shoots breaks, once the server says so.
        glm::vec3 const eye = g.eye();
        std::optional<Building::Hit> hit;
        lay_bricks(g.level().building);
        for (float angle = -1.0f; angle < 1.0f && !hit; angle += 0.02f) {
            auto const found = g.level().building.trace(eye, { std::sin(angle), -std::cos(angle), 0.05f }, 3000.0f);
            if (found && found->material == Material::Soft && found->block.y == kBlocks.y - 1)
                hit = found;
        }
        CHECK(hit, "no brick to shoot at");
        if (hit) {
            g.look_at(hit->point - hit->normal * 5.0f);
            g.input().buttons = controls::kAim;
            play(g, 0.3, [](int) {});
            for (int i = 1; i < kWallStrength; ++i) {
                g.look_at(hit->point - hit->normal * 5.0f);
                g.input().buttons = controls::kAim | controls::kFire;
                g.frame(1);
                g.input().buttons = controls::kAim;
                play(g, 0.2, [](int) {});
            }
            CHECK(g.player<Soldier>().state.aim > 0.9f, "the server has it aiming at %.1f", static_cast<double>(g.player<Soldier>().state.aim));
            CHECK(g.level().building.at(hit->block) == Material::Soft && g.count<Mark>() >= 2, "too soon, or no mark: %zu", g.count<Mark>());
            g.look_at(hit->point - hit->normal * 5.0f);
            g.input().buttons = controls::kAim | controls::kFire;
            g.frame(2);
            CHECK(g.level().building.at(hit->block) == Material::Soft, "it breaks the walls by itself");
            g.input().buttons = 0;
            play(g, 0.5, [](int) {});
            CHECK(g.level().building.at(hit->block) == Material::None, "the block is still there");
            CHECK(g.player<Weapon>().ammo < kGuns[0].magazine && g.player<Weapon>().ammo == g.player<Soldier>().state.ammo, "%d rounds, %d for the server",
                g.player<Weapon>().ammo, int(g.player<Soldier>().state.ammo));
        }

        // What it asked for, with the other gun in hand here and there.
        CHECK(g.player<Weapon>().loadout == kWorn.loadout && g.player<Soldier>().state.style == kWorn && g.player<Weapon>().charges == kKits[2].charges, "not what it picked");
        int const left = g.player<Weapon>().ammo;
        g.input().buttons = controls::kSecondary;
        play(g, 0.1, [](int) {});
        g.input().buttons = 0;
        CHECK(g.player<Weapon>().slot == 1 && g.player<Weapon>().ammo == kGuns[5].magazine, "it waits for the server, or %d rounds", g.player<Weapon>().ammo);
        // Up to the one who joined, and the robot down.
        std::size_t players = 0, shown = 0;
        play(g, 3.1, [&](int) {
            players = std::max(players, g.count<Soldier>());
            shown = std::max(shown, g.count<SoldierBody>());
        });
        SoldierState const& said = g.player<Soldier>().state;
        CHECK(said.slot == 1 && said.ammo == kGuns[5].magazine && said.spare == left && g.player<Weapon>().slot == 1 && g.player<Weapon>().spare == left,
            "the server has gun %d, %d and %d rounds, not %d", int(said.slot), int(said.ammo), int(said.spare), left);
        int down = 0;
        for (ecs::entity const target : g.targets())
            down += g.target(target).down;
        CHECK(down == 1, "%d robots down", down);
        // They went around, each as another of the models.
        std::set<std::size_t> looks;
        int moved = 0;
        for (std::size_t i = 0; i < stood.size(); ++i) {
            ecs::entity const target = g.targets()[i];
            moved += glm::distance(g.reg.get_components<ecs::Transform>()[target]->get_local_position(), stood[i]) > 50.0f;
            looks.insert(g.target(target).look);
        }
        CHECK(moved >= 2 && looks.size() == 3, "%d moved, %zu looks", moved, looks.size());
        CHECK(players == 2 && shown == 1, "%zu players, %zu shown", players, shown);
        // The building again, whole, and everybody back outside.
        play(g, 3.2, [](int) {});
        CHECK(g.level().round == 2 && g.level().seed == 7, "round %u, seed %u", g.level().round, g.level().seed);
        CHECK(standing(g.level().building) == standing(Building(7)), "not whole again");
        CHECK(std::abs(position().y - 350.0f) < 5.0f && off() < 2.0f, "at %.0f, %.1f off", static_cast<double>(position().y), static_cast<double>(off()));
        CHECK(g.count<Soldier>() == 1 && g.count<SoldierBody>() == 0, "the one who left is still there");
        CHECK(g.count<Target>() == static_cast<std::size_t>(g.level().targets), "%zu robots of %d", g.count<Target>(), g.level().targets);
    }
    for (pid_t const child : others) {
        int status = 0;
        waitpid(child, &status, 0);
        CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "another process failed");
    }
}

// The server plays too, and sees who joins.
void test_host(Libraries const& libraries)
{
    std::string const port = std::to_string(40000 + getpid() % 20000);
    std::fflush(stdout);
    pid_t const child = fork();
    if (child == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        Game g(libraries.game, libraries.systems, libraries.plugins, { "--connect=127.0.0.1:" + port });
        play(g, 1.2, [](int) {});
        CHECK(g.count<Soldier>() == 2 && g.count<SoldierBody>() == 1, "%zu players, %zu shown", g.count<Soldier>(), g.count<SoldierBody>());
        g.input().buttons = controls::kRight;
        play(g, 1.0, [](int) {});
        g.input().buttons = controls::kLeanLeft | controls::kCrouch;
        play(g, 0.8, [](int) {});
        // No latency: the goodbye would be kept by the simulated link.
        // B is the host's, while it isn't over.
        g.tap(KeyCode::B);
        play(g, 0.5, [](int) {});
        CHECK(g.level().round == 1, "a client starts it over");
        leave(g);
        std::fflush(stdout);
        _exit(g_failures != 0);
    }
    Game g(libraries.game, libraries.systems, libraries.plugins, { "--seed=7", "--server=" + port });
    g.disarm();
    CHECK(g.count<Soldier>() == 1 && g.count<SoldierBody>() == 0, "the host isn't alone");
    float went = 0.0f;
    float leaned = 0.0f;
    bool shown = false;
    bool ran = false;
    std::optional<glm::vec3> start;
    play(g, 5.0, [&](int) {
        for (std::size_t const id : g.reg.get_components<Soldier>().used_indices()) {
            if (g.reg.entity_from_index(id) == g.level().player)
                continue;
            glm::vec3 const now = g.reg.get_components<ecs::Transform>()[id]->get_local_position();
            start = start.value_or(now);
            went = std::max(went, glm::distance(now, *start));
            SoldierState const& state = g.reg.get_components<Soldier>()[id]->state;
            leaned = std::min(leaned, state.lean);
            ran = ran || state.pace >= 2;
            shown = shown || g.count<SoldierBody>() == 1;
        }
    });
    CHECK(went > 200.0f && ran && leaned < -0.9f && shown, "went %.0f, leaned %.1f, shown %d", static_cast<double>(went), static_cast<double>(leaned), shown);
    CHECK(g.count<Soldier>() == 1 && g.count<SoldierBody>() == 0, "the one who left is still there");
    int status = 0;
    waitpid(child, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "the client failed");
}

// The server's window is slow, or behind another one: its ticks come in
// bursts, some not at all. Whoever joined must not be pulled back for it.
void test_lag(Libraries const& libraries)
{
    std::string const port = std::to_string(30000 + getpid() % 10000);
    std::fflush(stdout);
    pid_t const child = fork();
    if (child == 0) {
        Game g(libraries.game, libraries.systems, libraries.plugins, { "--seed=7", "--server=" + port }, true);
        g.disarm();
        auto const start = std::chrono::steady_clock::now();
        // As Core: five ticks a frame at most, the rest is lost.
        while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(8500)) {
            int const slow = static_cast<int>((std::chrono::steady_clock::now() - start) / std::chrono::milliseconds(700)) % 4;
            int const wait = slow == 3 ? 250 : slow == 1 ? 70 : 16;
            std::this_thread::sleep_for(std::chrono::milliseconds(wait));
            g.frame(std::clamp(wait * 60 / 1000, 1, 5));
        }
        _exit(0);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    Game g(libraries.game, libraries.systems, libraries.plugins, { "--connect=127.0.0.1:" + port, "--net-latency=20", "--net-jitter=10", "--net-loss=2" });
    play(g, 1.5, [](int) {});
    auto const position = [&] { return g.player<ecs::Transform>().get_local_position(); };
    glm::vec3 last = position();
    float went = 0.0f;
    float worst = 0.0f;
    float pulled = 0.0f;
    play(g, 6.0, [&](int i) {
        // Back and forth, in, jumping, crouching, turning.
        std::uint32_t const ways[] = { controls::kForward | controls::kSprint, controls::kForward | controls::kRight, controls::kRight, controls::kBack,
            controls::kForward | controls::kJump, controls::kLeft, controls::kForward | controls::kCrouch };
        g.input().buttons = ways[static_cast<std::size_t>(i / 23 % 7)];
        g.input().axes[controls::kYawAxis] = controls::kStartYaw + std::sin(static_cast<float>(i) * 0.02f) * 0.6f;
        glm::vec3 const now = position();
        glm::vec3 const moved = now - last;
        // More than its speed: something else moved it.
        glm::vec2 const speed(g.player<physics::RigidBody3D>().linear_velocity);
        float const pull = glm::distance(glm::vec2(moved), speed / 60.0f);
        worst = std::max(worst, pull);
        pulled += pull > 2.0f ? pull : 0.0f;
        went += glm::length(glm::vec2(moved));
        last = now;
    });
    std::printf("lag: went %.0f, pulled %.0f in all, %.1f at worst\n", static_cast<double>(went), static_cast<double>(pulled), static_cast<double>(worst));
    CHECK(went > 800.0f, "went %.0f", static_cast<double>(went));
    CHECK(worst < 10.0f && pulled < went * 0.05f, "pulled back by %.1f at once, %.0f in all", static_cast<double>(worst), static_cast<double>(pulled));
    g.input().buttons = 0;
    play(g, 0.7, [](int) {});
    CHECK(glm::distance(position(), g.player<Soldier>().state.position) < 5.0f, "the server has it %.0f away",
        static_cast<double>(glm::distance(position(), g.player<Soldier>().state.position)));
    waitpid(child, nullptr, 0);
}

// Somebody runs across, far away in time: shot where the shooter sees them,
// they are hit, though the server has them elsewhere by then.
void test_rewind(Libraries const& libraries)
{
    // Between two ticks, no further back than what is kept, now if unknown.
    std::deque<Past> past;
    for (std::uint32_t tick = 100; tick < 110; ++tick)
        past.push_back({ tick, { static_cast<float>(tick), 0.0f, 0.0f }, {} });
    Past const now{ 0, { 500.0f, 0.0f, 0.0f }, {} };
    CHECK(std::abs(as_seen(past, 104.25, now).position.x - 104.25f) < 0.01f, "at %.2f", static_cast<double>(as_seen(past, 104.25, now).position.x));
    CHECK(as_seen(past, 3.0, now).position.x == 100.0f && as_seen(past, 0.0, now).position.x == 500.0f && as_seen(past, 400.0, now).position.x == 500.0f
            && as_seen({}, 104.0, now).position.x == 500.0f, "taken elsewhere");

    std::string const port = std::to_string(50000 + getpid() % 10000);
    std::fflush(stdout);
    pid_t const child = fork();
    if (child == 0) {
        Game g(libraries.game, libraries.systems, libraries.plugins, { "--seed=7", "--server=" + port }, true);
        g.disarm();
        ecs::entity const runner = g.reg.create_entity(ecs::Transform{}, Soldier{}, Stance{}, Health{ .left = 1e6f }, Weapon{}, input::PlayerInput{},
            physics::RigidBody3D{}, net::Replicated{});
        play(g, 7.0, [&](int i) {
            g.reg.get_components<ecs::Transform>()[runner]->set_local_position({ std::sin(static_cast<float>(i) * 0.025f) * 300.0f, 1000.0f, 0.0f });
            g.reg.get_components<physics::RigidBody3D>()[runner]->linear_velocity = {};
        });
        _exit(0);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    Game g(libraries.game, libraries.systems, libraries.plugins, { "--connect=127.0.0.1:" + port, "--net-latency=50", "--net-jitter=5" });
    play(g, 2.0, [](int) {});
    int const hits = g.player<Soldier>().state.hits;
    play(g, 2.5, [&](int) {
        for (std::size_t const id : g.reg.get_components<Soldier>().used_indices())
            if (g.reg.entity_from_index(id) != g.level().player)
                g.look_at(g.reg.get_components<ecs::Transform>()[id]->get_local_position() + glm::vec3(0.0f, 0.0f, 120.0f));
        g.input().buttons = controls::kAim | (g.player<Weapon>().aim > 0.95f ? controls::kFire : 0u);
    });
    g.input().buttons = 0;
    play(g, 0.5, [](int) {});
    int const shots = kGuns[0].magazine - g.player<Weapon>().ammo;
    int const hit = g.player<Soldier>().state.hits - hits;
    std::printf("rewind: %d of %d hit\n", hit, shots);
    CHECK(shots >= 15 && hit >= shots * 8 / 10, "%d of %d hit", hit, shots);
    waitpid(child, nullptr, 0);
}

void test_menu(Libraries const& libraries)
{
    using tactical::Screen;
    // Not the player's own.
    std::string const profile = (std::filesystem::temp_directory_path() / ("tactical_style_" + std::to_string(getpid()))).string();
    Game g(libraries.game, libraries.systems, libraries.plugins, { "--profile=" + profile });
    auto& values = g.resource<ui::Values>();
    auto const click = [&](char const *action) {
        g.resource<ui::Clicks>().add({ action, g.level().player });
        g.frame(3);
    };
    g.frame(10);
    CHECK(g.level().screen == Screen::Main && g.level().time < 0.1f && g.level().targets > 0, "no main menu, or no robots behind it");

    // The letters of an address aren't the game's keys.
    std::uint32_t const seed = g.level().seed;
    click("join");
    g.tap(KeyCode::N);
    g.frame(3);
    CHECK(g.level().screen == Screen::Join && g.level().seed == seed, "another building while typing");
    values.set("address", "");
    click("connect");
    CHECK(g.state->library_requests.empty(), "connects to nothing");
    g.tap(KeyCode::Escape);
    CHECK(g.level().screen == Screen::Main, "no way back");

    // Its look: shown in front of it, on its own hands, and kept.
    click("style");
    CHECK(g.level().screen == Screen::Style && g.count<SoldierBody>() == 1, "%zu bodies to look at", g.count<SoldierBody>());
    click("outfit");
    click("outfit");
    click("skin");
    click("weapon");
    click("primary");
    click("secondary_sight");
    click("kit");
    // Another gun, its own sight.
    Style const picked{ 2, 1, 1, { 1, 0, 1, kGuns[1].sight, 1 } };
    CHECK(values.text("gun0") == kGuns[1].name && values.text("gun0_4") == "35" && values.number("gun1_4_ratio") < values.number("gun0_4_ratio") && values.text("gun1_7") == "× 1",
        "it says %s rounds", values.text("gun0_4").c_str());
    CHECK(g.player<Weapon>().loadout == picked.loadout && g.player<Weapon>().ammo == kGuns[1].magazine && g.player<Weapon>().charges == 1 && g.player<Health>().armor < 1.0f,
        "%d rounds, %d charges", g.player<Weapon>().ammo, g.player<Weapon>().charges);
    CHECK(g.level().style == picked && values.text("outfit") == style::kOutfits[2].name, "picked %s", to_text(g.level().style).c_str());
    auto const wears = [&](renderer::Color const& color) {
        int count = 0;
        auto& all = g.reg.get_components<components3d::MaterialColors>();
        for (std::size_t const id : all.used_indices())
            count += !all[id]->colors.empty() && all[id]->colors[0].r() == color.r() && all[id]->colors[0].b() == color.b();
        return count;
    };
    g.frame(3);
    CHECK(wears(style::kOutfits[2].main) == 2 && wears(style::kWeapons[1].main) == 2, "%d in that outfit, %d such weapons",
        wears(style::kOutfits[2].main), wears(style::kWeapons[1].main));
    std::string kept;
    std::getline(std::ifstream(profile) >> std::ws, kept);
    std::filesystem::remove(profile);
    CHECK(style_from(kept) == picked && style_from("9 0 0 0 0 0") == Style{} && style_from("0 0 0 0 0 3") == Style{} && to_text(style_from("1 1 1")) == "1 1 1 0 0 0 0 0" && style_from("0 0 0 0 0 0 9 0") == Style{} && style_from("a") == Style{} && style_from("") == Style{}, "kept '%s'", kept.c_str());
    for (std::size_t i = 2; i < style::kOutfits.size(); ++i)
        click("outfit");
    CHECK(g.level().style.outfit == 0, "the last outfit isn't followed by the first");
    std::filesystem::remove(profile);
    click("back");
    g.frame(3);
    CHECK(g.level().screen == Screen::Main && g.count<SoldierBody>() == 0 && g.count<HeldWeapon>() == g.count<Target>(), "its picture stays");

    // Without robots, and the click on the button isn't a shot.
    click("robots");
    CHECK(values.text("robots") == "non" && g.level().targets > 0, "changed before it's played");
    auto& mouse = g.resource<input::ButtonInput<input::MouseButton>>();
    mouse.press(input::MouseButton::Left);
    g.frame();
    click("play");
    CHECK(!g.level().paused() && g.level().seed == seed && g.count<Target>() == 0 && !g.level().won(), "%zu robots left", g.count<Target>());
    CHECK(!g.player<input::InputBindings>().enabled, "the click shoots");
    mouse.release(input::MouseButton::Left);
    g.frame(2);
    CHECK(g.player<input::InputBindings>().enabled && g.level().time > 0.0f, "not playing");

    g.tap(KeyCode::Escape);
    click("robots");
    click("next");
    CHECK(!g.level().paused() && g.level().seed != seed && g.count<Target>() > 0, "no robots in the next one");
    g.tap(KeyCode::Escape);
    click("leave");
    CHECK(g.level().screen == Screen::Main && g.state->library_requests.empty(), "not back to the menu");

    click("host");
    CHECK(g.resource<net::Network>().is_server() && g.state->library_requests.size() == 1, "doesn't host: %s", g.resource<net::Network>().status().c_str());
    g.state->library_requests.clear();
    // A server of another version: said, not played with players no one sees.
    g.level().other_version = true;
    g.frame(2);
    CHECK(!g.resource<net::Network>().is_server() && g.state->library_requests.size() == 1 && g.resource<net::Network>().status().find("version") != std::string::npos,
        "it goes on: %s", g.resource<net::Network>().status().c_str());
    g.state->library_requests.clear();
    click("quit");
    CHECK(g.state->should_stop, "doesn't quit");
}

void test_flow(Game& g)
{
    g.player<Weapon>() = Weapon{};
    g.hold(controls::kFire, 200);
    CHECK(g.player<Weapon>().ammo == 0, "%d left", g.player<Weapon>().ammo);
    g.hold(controls::kReload, 1);
    g.frame(115);
    CHECK(g.player<Weapon>().ammo == kGuns[0].magazine, "not reloaded");

    float const time = g.level().time;
    g.tap(KeyCode::Escape);
    g.frame(30);
    CHECK(g.level().paused() && g.level().time - time < 0.1f, "not paused");
    CHECK(!g.resource<ui::Values>().text("menu_pause").empty() && g.resource<ui::Values>().text("hud").empty(), "the pause isn't shown");
    g.tap(KeyCode::Escape);
    g.frame(2);
    CHECK(!g.level().paused() && g.level().time > time, "still paused");

    // The same again: as at the start, nothing left behind.
    g.tap(KeyCode::B);
    g.frame(3);
    std::size_t const entities = g.reg.alive_entity_count();
    CHECK(g.level().seed == 7 && g.level().targets_down == 0 && g.level().shots == 0, "not started again");
    CHECK(!find_wall(g, Material::Soft) || g.count<Lifetime>() == 0, "debris left");
    g.tap(KeyCode::B);
    g.frame(3);
    CHECK(g.reg.alive_entity_count() == entities, "%zu entities, %zu before", g.reg.alive_entity_count(), entities);
    for (int i = 0; i < 5; ++i) {
        g.tap(KeyCode::N);
        g.frame(20);
        CHECK(g.level().targets == static_cast<int>(g.count<Target>()) && g.level().targets_down == 0, "building %u", g.level().seed);
        CHECK(std::abs(g.player<ecs::Transform>().get_local_position().z) < 2.0f, "the player falls, building %u", g.level().seed);
    }

    g.disarm();
    for (ecs::entity const target : g.targets())
        g.target(target).health = 1.0f;
    int shot = 0;
    for (ecs::entity const target : g.targets()) {
        bool const seen = g.shoot_at(target, BodyPart::Head);
        shot += seen;
        glm::vec3 const at = g.reg.get_components<ecs::Transform>()[target]->get_local_position();
        CHECK(g.target(target).down, "%s, the one at %.0f %.0f", seen ? "missed" : "no view of it", static_cast<double>(at.x), static_cast<double>(at.y));
    }
    CHECK(shot == g.level().targets && g.level().won(), "%d of %d down, building %u", g.level().targets_down, g.level().targets, g.level().seed);
    g.frame(2);
    CHECK(g.resource<ui::Values>().text("banner").find("sécurisé") != std::string::npos, "the end isn't told");
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s <test> <game library> <directory of its systems, or \"\"> <plugin library>...\n"
            "Plays the tactical game a little, without a window. <test>: start, keys, targets, friends, walls, windows, enemies, stealth, moves, stairs, floors, flow, menu, net, host, lag, rewind or all.\nExample: ctest --test-dir build -R tactical\n", argv[0]);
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
    if (!std::strcmp(argv[1], "net") || !std::strcmp(argv[1], "all")) {
        test_net({ argv[2], argv[3], { argv + 4, argv + argc } });
        std::printf("%s net\n", g_failures == 0 ? "[ ok ]" : "[FAIL]");
    }
    if (!std::strcmp(argv[1], "lag") || !std::strcmp(argv[1], "all")) {
        int const before = g_failures;
        test_lag({ argv[2], argv[3], { argv + 4, argv + argc } });
        std::printf("%s lag\n", g_failures == before ? "[ ok ]" : "[FAIL]");
    }
    if (!std::strcmp(argv[1], "rewind") || !std::strcmp(argv[1], "all")) {
        int const before = g_failures;
        test_rewind({ argv[2], argv[3], { argv + 4, argv + argc } });
        std::printf("%s rewind\n", g_failures == before ? "[ ok ]" : "[FAIL]");
    }
    if (!std::strcmp(argv[1], "menu") || !std::strcmp(argv[1], "all")) {
        int const before = g_failures;
        test_menu({ argv[2], argv[3], { argv + 4, argv + argc } });
        std::printf("%s menu\n", g_failures == before ? "[ ok ]" : "[FAIL]");
    }
    if (!std::strcmp(argv[1], "host") || !std::strcmp(argv[1], "all")) {
        int const before = g_failures;
        test_host({ argv[2], argv[3], { argv + 4, argv + argc } });
        std::printf("%s host\n", g_failures == before ? "[ ok ]" : "[FAIL]");
    }
    for (Test const& test : { Test{ "start", test_start }, Test{ "keys", test_keys }, Test{ "targets", test_targets }, Test{ "friends", test_friends }, Test{ "loadout", test_loadout }, Test{ "walls", test_walls }, Test{ "windows", test_windows }, Test{ "enemies", test_enemies }, Test{ "stealth", test_stealth }, Test{ "moves", test_moves }, Test{ "stairs", test_stairs }, Test{ "floors", test_floors }, Test{ "flow", test_flow } }) {
        if (std::strcmp(argv[1], "all") && std::strcmp(argv[1], test.name))
            continue;
        int const before = g_failures;
        // One with light walls to try on the ground floor.
        Game game(argv[2], argv[3], { argv + 4, argv + argc }, { test.run == test_walls || test.run == test_loadout ? "--seed=54" : "--seed=7" });
        if (test.run != test_enemies && test.run != test_stealth && test.run != test_moves)
            game.disarm();
        game.frame(60);
        test.run(game);
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 && g_checks > 0 ? 0 : 1;
}
