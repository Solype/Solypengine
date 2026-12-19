// The real game, its libraries opened as the engine does, going through its
// scenes: main menu, levels, restart, back. Its systems run for a few
// seconds. No window, no renderer, and the engine itself isn't started.
//
//   game_tests <game library> <directory of its systems, or ""> <plugin library>...
//
// The plugins in the order they depend on each other. Run by ctest.
#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "ArenaControls.hpp"
#include "World.hpp"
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
#include "graphics/Picking.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "input/InputEvents.hpp"
#include "input/PlayerInput.hpp"
#include "scenes/Scenes.hpp"
#include "systems/TransformSystem.hpp"
#include "ui/Components.hpp"
#include "ui/Interface.hpp"
#include "ui/Values.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using bullethell::Phase;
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

struct Paths {
    std::string game;
    std::string systems;
    std::vector<std::string> plugins;
};

struct Game {
    // Before the registry: what's in it is their code.
    std::vector<std::unique_ptr<DLLdr::DLLoader<PluginInterface>>> plugin_loaders;
    DLLdr::DLLoader<GameInterface> loader;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    SystemLibraries systems;
#endif
    ecs::registry reg;
    std::unique_ptr<GameInterface> game;
    ecs::EngineState *state;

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

    explicit Game(Paths const& paths)
    {
        describe_native_components(reg);
        reg.register_component<input::PlayerInput>();
        reg.register_component<input::InputBindings>();
        reg.register_component<components3d::NotOccluding>();
        reg.register_component<components3d::CuboidChunk>();
        reg.register_component<ecs::DrawnRotation>();
        reg.register_component<ecs::SceneObject>();
        reg.emplace_resource<renderer::WindowInfo>(1280, 720, "test");
        reg.emplace_resource<renderer::Environment>();
        reg.emplace_resource<renderer::CameraView>();
        reg.emplace_resource<renderer::SceneOccluders>();
        reg.emplace_resource<renderer::TextMetrics>();
        reg.emplace_resource<input::ButtonInput<KeyCode>>();
        reg.emplace_resource<input::ButtonInput<input::MouseButton>>();
        reg.emplace_resource<assets::AssetStore>();
#ifdef SOLYPENGINE_EDITOR_TOOLS
        reg.emplace_resource<ecs::SceneDraft>();
#endif
        state = &reg.emplace_resource<ecs::EngineState>();
        reg.register_event<input::KeyEvent>(ecs::EventScope::Frame);
        reg.register_event<input::CursorMovedEvent>(ecs::EventScope::Frame);
        reg.register_event<input::MouseButtonEvent>(ecs::EventScope::Frame);
        reg.register_event<input::TextEvent>(ecs::EventScope::Frame);
        reg.systems().add_system(std::make_unique<TransformSystem>());

        for (std::string const& path : paths.plugins) {
            auto& from = *plugin_loaders.emplace_back(std::make_unique<DLLdr::DLLoader<PluginInterface>>());
            from.open(path);
            auto const plugin = from.getSym("starter");
            initialize(path, *plugin, declared_by(from));
        }
        loader.open(paths.game);
        game = loader.getSym("starter");
        ecs::Declarations declared = declared_by(loader);
#ifdef SOLYPENGINE_EDITOR_TOOLS
        if (auto const headers = reinterpret_cast<char const *(*)()>(loader.find("solypengine_shared_headers"))) {
            systems.open(paths.systems, headers(), std::move(declared));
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
            keys().clear();
            reg.run_update_systems(kTick);
            reg.run_graphics_systems(kTick);
            std::vector<std::function<void(ecs::registry&)>> functions;
            functions.swap(state->between_frames);
            for (auto const& function : functions)
                function(reg);
        }
    }

    input::ButtonInput<KeyCode>& keys()
    {
        return *reg.resource<input::ButtonInput<KeyCode>>().operator->().operator->();
    }
    void tap(KeyCode key)
    {
        keys().press(key);
        reg.event<input::KeyEvent>()->send({ key, true });
        frame();
        keys().release(key);
        frame(2);
    }
    // Down to the button of the screen shown that does `action`, and Enter.
    void choose(std::string const& action)
    {
        auto& buttons = reg.get_components<ui::Button>();
        for (std::size_t i = 0; i <= buttons.used_indices().size(); ++i) {
            auto const selected = resource<ui::Interface>().selected();
            if (selected && buttons.contains(*selected) && buttons[*selected]->action == action) {
                tap(KeyCode::Enter);
                return;
            }
            tap(KeyCode::Down);
        }
        CHECK(false, "no button for %s", action.c_str());
    }
    // The only screens there are.
    bool shows(std::vector<std::string> const& screens)
    {
        auto& scenes = resource<scenes::Scenes>();
        return std::ranges::all_of(scenes.names(), [&](std::string const& name) {
            return !bullethell::is_screen(name) || scenes.is_open(name) == (std::ranges::find(screens, name) != screens.end());
        });
    }
    // Whether a text shown is exactly that.
    bool reads(std::string const& content)
    {
        auto& texts = reg.get_components<components2d::Text>();
        auto& visible = reg.get_components<components2d::Visibility>();
        return std::ranges::any_of(texts.used_indices(), [&](std::size_t id) {
            return texts[id]->content == content && visible.contains(id) && visible[id]->visible;
        });
    }

    template<typename T>
    T& resource() { return *reg.resource<T>().operator->().operator->(); }
    bullethell::GameFlow& flow() { return resource<bullethell::GameFlow>(); }
    bullethell::World& world() { return resource<bullethell::World>(); }
    std::string scene() { return resource<scenes::Scenes>().current(); }
    template<typename T>
    std::size_t count() { return reg.get_components<T>().used_indices().size(); }
    template<typename T>
    T& player() { return *reg.get_components<T>()[world().player]; }

    glm::vec3 place_of(std::string const& name)
    {
        auto& names = reg.get_components<ecs::Name>();
        for (std::size_t const index : names.used_indices())
            if (names[index]->value == name)
                return reg.get_components<ecs::Transform>()[index]->get_local_position();
        CHECK(false, "no %s", name.c_str());
        return {};
    }
};

void test_play(Paths const& paths)
{
    Game g(paths);
    CHECK(g.scene() == bullethell::kMenuScene && g.flow().phase == Phase::Menu, "starts on %s", g.scene().c_str());
    g.frame(60);
    CHECK(g.state->effective_time_scale() == 1.0f, "the menu's backdrop is frozen");
    CHECK(!g.world().terminal && !g.world().diegetic && g.count<bullethell::DungeonPiece>() == 0, "the arena's things in the menu");
    CHECK(std::abs(g.player<ecs::Transform>().get_local_position().z) < 1.0f, "the player falls");
    std::size_t const in_menu = g.reg.alive_entity_count();
    CHECK(g.shows({ "ui_menu" }) && g.reads("Niveau : arena") && g.reads("Une démo Solypengine"), "not the main menu");

    // Typing an address, and back.
    g.choose("join");
    CHECK(g.flow().phase == Phase::Join && g.shows({ "ui_join" }), "not the join screen");
    g.reg.event<input::TextEvent>()->send({ U'7' });
    g.tap(KeyCode::S);
    CHECK(g.reads("127.0.0.17_"), "not typed");
    g.tap(KeyCode::Escape);
    CHECK(g.flow().phase == Phase::Menu && g.shows({ "ui_menu" }), "not back");

    g.choose("play");
    CHECK(g.scene() == bullethell::kFirstLevel && g.flow().phase == Phase::Playing, "on %s", g.scene().c_str());
    g.frame(2);
    CHECK(g.world().terminal && g.world().diegetic && g.count<bullethell::DungeonPiece>() > 10, "not the whole arena");
    glm::vec3 const crate = g.place_of("Crate 5");
    std::size_t const in_arena = g.reg.alive_entity_count();

    CHECK(g.shows({ "ui_hud" }) && g.reads("PV"), "no HUD");
    g.tap(KeyCode::F3);
    g.frame(2);
    CHECK(g.shows({ "ui_hud", "ui_debug" }), "no debug overlay");
    g.tap(KeyCode::F3);
    g.frame(2);
    CHECK(g.shows({ "ui_hud" }), "the debug overlay stays");

    // A run goes on: robots, a hit taken, a crate shoved, elsewhere.
    g.resource<bullethell::ArenaControls>().auto_spawn = true;
    g.frame(240);
    CHECK(g.count<bullethell::Enemy>() > 0, "no robot");
    g.player<ecs::Transform>().set_local_position({ 40.0f, 200.0f, 0.0f });
    g.player<bullethell::Health>().current = 1;
    g.player<bullethell::Health>().invulnerable_timer = 100.0f;
    auto& names = g.reg.get_components<ecs::Name>();
    for (std::size_t const index : names.used_indices())
        if (names[index]->value == "Crate 5")
            g.reg.get_components<ecs::Transform>()[index]->set_local_position({ -300.0f, 0.0f, 0.0f });
    auto const seed = g.resource<bullethell::ArenaControls>().dungeon_seed;
    g.frame(10);

    g.tap(KeyCode::Escape);
    CHECK(g.flow().phase == Phase::Paused && g.state->effective_time_scale() == 0.0f, "not paused");
    CHECK(g.shows({ "ui_pause" }), "not the pause screen");
    g.choose("resume");
    CHECK(g.flow().phase == Phase::Playing && g.shows({ "ui_hud" }) && !g.resource<ui::Interface>().selected(), "not resumed");
    g.tap(KeyCode::Escape);
    g.resource<bullethell::ArenaControls>().auto_spawn = false;
    g.choose("restart");
    g.frame();
    CHECK(g.scene() == bullethell::kFirstLevel && g.flow().phase == Phase::Playing, "not started again");
    CHECK(g.count<bullethell::Enemy>() == 0 && g.count<bullethell::EnemyBullet>() == 0, "the last run's robots");
    CHECK(glm::length(g.player<ecs::Transform>().get_local_position()) < 1.0f
        && g.player<bullethell::Health>().current == g.player<bullethell::Health>().max, "the player as it was");
    CHECK(glm::length(g.place_of("Crate 5") - crate) < 1.0f, "the crate as it was");
    CHECK(g.resource<bullethell::Stats>().survived_time < 0.2f, "the last run's time");
    CHECK(g.resource<bullethell::ArenaControls>().dungeon_seed == seed, "another dungeon");
    CHECK(g.reg.alive_entity_count() == in_arena, "%zu entities, %zu at first", g.reg.alive_entity_count(), in_arena);

    g.tap(KeyCode::Escape);
    g.choose("main_menu");
    CHECK(g.scene() == bullethell::kMenuScene && g.flow().phase == Phase::Menu, "not back to the menu");
    CHECK(g.reg.alive_entity_count() == in_menu, "%zu entities, %zu at first", g.reg.alive_entity_count(), in_menu);

    // Every level, whatever scenes there are.
    for (std::string const& name : g.resource<scenes::Scenes>().names()) {
        if (!bullethell::is_level(name))
            continue;
        g.choose("level");
        std::string const level = g.flow().level;
        g.choose("play");
        CHECK(g.scene() == level && g.flow().phase == Phase::Playing, "%s instead of %s", g.scene().c_str(), level.c_str());
        g.frame(300);
        CHECK(g.player<ecs::Transform>().get_local_position().z > -1.0f, "the player falls through %s", level.c_str());
        if (g.flow().phase == Phase::Playing)
            g.tap(KeyCode::Escape);
        else
            CHECK(g.shows({ "ui_game_over" }), "no game over screen");
        g.choose("main_menu");
        CHECK(g.scene() == bullethell::kMenuScene, "stuck in %s", level.c_str());
    }
    CHECK(g.flow().level == bullethell::kFirstLevel, "didn't go round: on %s", g.flow().level.c_str());
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
// The editor's Play: the level at once, the one being edited.
void test_play_from_the_editor(Paths const& paths)
{
    Game g(paths);
    g.state->editing = true;
    g.resource<scenes::Scenes>().open("entrepot");
    g.frame(2);
    CHECK(g.shows({}), "the game adds its screens to what is edited");
    g.state->editing = false;
    g.state->start_level = true;
    g.frame(3);
    CHECK(g.shows({ "ui_hud" }), "no HUD");
    CHECK(g.scene() == "entrepot" && g.flow().phase == Phase::Playing && !g.state->start_level, "on %s", g.scene().c_str());
    g.frame(180);
    CHECK(g.count<bullethell::Enemy>() > 0, "its robots don't come by themselves");

    // A screen edited: played from the main menu.
    g.state->editing = true;
    g.resource<scenes::Scenes>().open("ui_pause");
    g.frame(2);
    g.state->editing = false;
    g.state->start_level = true;
    g.frame(3);
    CHECK(g.scene() == bullethell::kMenuScene && g.shows({ "ui_menu" }), "on %s", g.scene().c_str());
}
#endif

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s <game library> <directory of its systems, or \"\"> <plugin library>...\n"
            "Goes through the game's scenes, without a window.\nExample: ctest --test-dir build -R game\n", argv[0]);
        return 0;
    }
    if (argc < 4) {
        std::printf("libraries missing, see --help\n");
        return 2;
    }
    Paths const paths{ argv[1], argv[2], { argv + 3, argv + argc } };
    struct Test {
        char const *name;
        void (*run)(Paths const&);
    };
    Test const tests[] = {
        { "menu, levels, restart, menu", test_play },
#ifdef SOLYPENGINE_EDITOR_TOOLS
        { "played from the editor", test_play_from_the_editor },
#endif
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run(paths);
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
