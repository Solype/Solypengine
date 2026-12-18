// A game whose systems are libraries of their own (SystemLibraries): each
// one replaced while the game runs, the rest left as it was.
//
//   split_systems_tests <directory of the fixtures> [system library...]
//
// The libraries after it (the real game's systems) are only opened, every
// function they call looked for, and closed. Run by ctest.
#include "ecs/Registry.hpp"
#include "environment/loader/DLLoader.hpp"
#include "game/GameInterface.hpp"
#include "game/SystemLibraries.hpp"
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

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

// The first members of split_fixture.cpp's Counter.
struct CounterView {
    int count;
    int ticks;
    int reported;
    char const *last;
};

struct Fixture {
    fs::path built;
    fs::path directory = fs::current_path() / "split_current.systems";
    ecs::registry reg;
    DLLdr::DLLoader<GameInterface> loader;
    std::unique_ptr<GameInterface> game;
    SystemLibraries systems;
    int written = 0;

    explicit Fixture(fs::path from) : built(std::move(from))
    {
        fs::remove_all(directory);
        fs::create_directories(directory);
    }

    ~Fixture()
    {
        fs::remove_all(directory);
        fs::remove(directory / ".." / "split_current_game.so");
    }

    // As the build does: complete, then moved into place.
    void build(std::string const& name, std::string const& fixture)
    {
        fs::path const fresh = directory / (name + ".so.new");
        fs::copy_file(built / ("libsplit_" + fixture + ".so"), fresh, fs::copy_options::overwrite_existing);
        // Never the same date twice, however fast the test goes.
        fs::last_write_time(fresh, fs::file_time_type::clock::now() + std::chrono::seconds(++written));
        fs::rename(fresh, directory / (name + ".so"));
    }

    // As a linker does: another file.
    void build_game()
    {
        fs::path const file = directory / ".." / "split_current_game.so";
        fs::remove(file);
        fs::copy_file(built / "libsplit_game.so", file);
    }

    // How many times CountSystem ran, according to the game's library.
    int calls() { return reinterpret_cast<int& (*)()>(loader.find("split_calls"))(); }

    void open()
    {
        build_game();
        loader.open((directory / ".." / "split_current_game.so").string());
        game = loader.getSym("starter");
        auto const headers = reinterpret_cast<char const *(*)()>(loader.find("solypengine_shared_headers"));
        auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(loader.find("solypengine_declarations"));
        systems.open(directory, headers(), *find());
        reg.begin_owner("game");
        systems.declarations().register_components(reg);
        game->on_init(reg);
        systems.declarations().add_systems(reg);
        reg.end_owner();
        reg.systems().build_dependencies(false);
    }

    void refresh()
    {
        reg.begin_owner("game");
        systems.refresh(reg);
        reg.end_owner();
    }

    void close()
    {
        reg.delete_all_entities();
        reg.unload_owner("game");
        game.reset();
        systems.close();
        loader.close();
    }

    CounterView const& counter()
    {
        static CounterView const none { -1, -1, -1, "" };
        for (auto const *info : reg.component_infos())
            if (info->name == "split::Counter")
                for (std::size_t id = 0; id < reg.entity_id_limit(); ++id)
                    if (void *found = info->find(reg, reg.entity_from_index(id)))
                        return *static_cast<CounterView const *>(found);
        return none;
    }

    bool has(char const *system) { return reg.systems().find_system(system).has_value(); }

    void tick(int times = 1)
    {
        for (int i = 0; i < times; ++i)
            reg.run_systems(0.1f);
    }
};

bool mapped(std::string const& part)
{
    std::ifstream maps("/proc/self/maps");
    for (std::string line; std::getline(maps, line);)
        if (line.find(part) != std::string::npos)
            return true;
    return false;
}

void test_replace(fs::path const& built)
{
    Fixture f(built);
    f.build("CountSystem", "count_1");
    f.build("ReportSystem", "report_1");
    f.open();
    CHECK(f.has("split::CountSystem") && f.has("split::ReportSystem"), "not both there");
    f.tick(3);
    CHECK(f.counter().count == 3 && f.counter().ticks == 3, "%d, %d", f.counter().count, f.counter().ticks);
    CHECK(f.counter().reported == 3, "ReportSystem ran first: %d", f.counter().reported);

    f.refresh();
    f.tick();
    CHECK(f.counter().ticks == 4, "replaced with nothing new: %d", f.counter().ticks);

    // The entity goes on, the system starts over, its place is kept. It
    // joins the game that runs, not the one built since.
    f.build_game();
    f.build("CountSystem", "count_2");
    f.refresh();
    CHECK(!std::strcmp(f.counter().last, "version 1"), "a text of the old one: %s", f.counter().last);
    f.tick();
    CHECK(f.counter().count == 14 && f.counter().ticks == 1, "%d, %d", f.counter().count, f.counter().ticks);
    CHECK(f.calls() == 5, "with another copy of the game: %d", f.calls());
    CHECK(f.counter().reported == 14, "no longer before ReportSystem: %d", f.counter().reported);

    // The other way round: the orders of what isn't replaced hold too.
    f.build("ReportSystem", "report_1");
    f.refresh();
    f.tick();
    CHECK(f.counter().count == 24 && f.counter().ticks == 2, "%d, %d", f.counter().count, f.counter().ticks);
    CHECK(f.counter().reported == 24, "ReportSystem ran first: %d", f.counter().reported);

    // Those that can't be taken: the one running goes on.
    for (char const *refused : { "count_3", "count_4" }) {
        int const count = f.counter().count;
        int const ticks = f.counter().ticks;
        f.build("CountSystem", refused);
        f.refresh();
        f.tick();
        CHECK(f.counter().count == count + 10 && f.counter().ticks == ticks + 1, "%s: %d, %d", refused,
            f.counter().count, f.counter().ticks);
    }

    // Each waiting for the other: without it, rather than stopping.
    f.build("CountSystem", "count_5");
    f.refresh();
    CHECK(!f.has("split::CountSystem"), "there, in a cycle");
    int const stopped = f.counter().count;
    f.tick();
    CHECK(f.counter().count == stopped, "still counting");
    f.build("CountSystem", "count_1");
    f.refresh();
    f.tick();
    CHECK(f.counter().count == stopped + 1 && f.counter().reported == stopped + 1, "not back: %d, %d",
        f.counter().count, f.counter().reported);

    // Its file removed, then back.
    fs::remove(f.directory / "CountSystem.so");
    f.refresh();
    CHECK(!f.has("split::CountSystem") && f.has("split::ReportSystem"), "not just that one gone");
    f.tick();
    f.build("CountSystem", "count_2");
    f.refresh();
    f.tick();
    CHECK(f.counter().count == stopped + 11 && f.counter().reported == stopped + 11, "%d, %d", f.counter().count,
        f.counter().reported);

    f.close();
    CHECK(!mapped("split_current") && !mapped("libsplit_"), "still in memory once closed");

    // Then the game again.
    f.open();
    f.tick(2);
    CHECK(f.counter().count == 20, "%d", f.counter().count);
    f.close();
}

void test_complete(std::vector<std::string> const& files)
{
    for (std::string const& file : files) {
        void *library = dlopen(file.c_str(), RTLD_NOW);
        CHECK(library, "%s", dlerror());
        if (!library)
            continue;
        auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(dlsym(library, "solypengine_declarations"));
        std::string const name = fs::path(file).stem().string();
        CHECK(find && find()->systems.size() == 1 && find()->systems[0].name().ends_with(name),
            "%s doesn't declare just its system", file.c_str());
        dlclose(library);
    }
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s <directory of the fixtures> [system library...]\n"
                    "Checks that a game's systems are replaced while it runs. `ctest` gives the arguments.\n"
                    "Example: %s build/engine games/bullethell.systems/EnemyAISystem.so\n", argv[0], argv[0]);
        return 0;
    }
    if (argc < 2) {
        std::fprintf(stderr, "the fixtures' directory is needed, see --help\n");
        return 2;
    }
    test_replace(argv[1]);
    test_complete({ argv + 2, argv + argc });
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
