// Unloading and reloading libraries for real: after it, nothing of the old
// one may be left in memory, or the engine would keep running the old code.
//
//   reload_tests <fixture 1> <fixture 2> [library...]
//
// The libraries after the fixtures (the plugins, the game) are only opened
// and closed, none is started. Run by ctest.
#include "components/Transform.hpp"
#include "ecs/Declarations.hpp"
#include "ecs/Registry.hpp"
#include "environment/loader/DLLoader.hpp"
#include "game/GameInterface.hpp"
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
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

bool is_loaded(std::string const& file)
{
    void *library = dlopen(file.c_str(), RTLD_LAZY | RTLD_NOLOAD);
    if (library)
        dlclose(library);
    return library != nullptr;
}

// As Core does.
struct Loaded {
    DLLdr::DLLoader<GameInterface> loader;
    std::unique_ptr<GameInterface> game;

    void open(ecs::registry& reg, std::string const& file, std::string const& owner)
    {
        loader.open(file);
        game = loader.getSym("starter");
        auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(loader.find("solypengine_declarations"));
        reg.begin_owner(owner);
        find()->register_components(reg);
        game->on_init(reg);
        find()->add_systems(reg);
        reg.end_owner();
        reg.systems().build_dependencies(false);
    }

    void close(ecs::registry& reg, std::string const& owner)
    {
        reg.delete_all_entities();
        reg.unload_owner(owner);
        game.reset();
        loader.close();
    }
};

ecs::ComponentInfo const *counter_info(ecs::registry& reg)
{
    for (auto const *info : reg.component_infos())
        if (info->name == "fixture::Counter")
            return info;
    return nullptr;
}

std::int64_t value(ecs::registry& reg, std::size_t field)
{
    ecs::ComponentInfo const *info = counter_info(reg);
    for (std::size_t id = 0; id < reg.entity_id_limit(); ++id)
        if (void *counter = info->find(reg, reg.entity_from_index(id)))
            return std::get<std::int64_t>(info->fields.at(field).get(counter));
    return -1;
}

void test_reload(std::string const& first, std::string const& second)
{
    std::string const file = (std::filesystem::current_path() / "reload_current.so").string();
    auto const rebuild = [&file](std::string const& built) {
        // As a linker does: a new file, not over the one that may be open.
        std::filesystem::remove(file);
        std::filesystem::copy_file(built, file);
    };

    ecs::registry reg;
    reg.register_component<ecs::Transform>();
    Loaded library;
    for (int round = 0; round < 3; ++round) {
        rebuild(first);
        library.open(reg, file, "game");
        CHECK(library.game->name == "fixture 1", "loaded %s", library.game->name.c_str());
        CHECK(counter_info(reg) && counter_info(reg)->fields.size() == 1, "not the first one's fields");
        for (int i = 0; i < 3; ++i)
            reg.run_systems(0.1f);
        CHECK(value(reg, 0) == 3, "counted %d", static_cast<int>(value(reg, 0)));
        library.close(reg, "game");
        CHECK(!is_loaded(file), "still in memory once closed");
        CHECK(!counter_info(reg), "its component is still there");

        rebuild(second);
        library.open(reg, file, "game");
        CHECK(library.game->name == "fixture 2", "the old code again: %s", library.game->name.c_str());
        CHECK(counter_info(reg) && counter_info(reg)->fields.size() == 2, "not the new fields");
        for (int i = 0; i < 3; ++i)
            reg.run_systems(0.1f);
        CHECK(value(reg, 0) == 6 && value(reg, 1) == 8, "counted %d, %d", static_cast<int>(value(reg, 0)),
            static_cast<int>(value(reg, 1)));
        library.close(reg, "game");
        CHECK(!is_loaded(file), "still in memory once closed");
    }
    std::filesystem::remove(file);
}

// Two libraries declaring the same types, like a game including a plugin's
// headers: they stay the first one's, whatever becomes of the other.
// From the same source, that is: with a member more, they couldn't share
// the components in memory.
void test_shared_declarations(std::string const& plugin)
{
    std::string const game = (std::filesystem::current_path() / "reload_other.so").string();
    std::filesystem::copy_file(plugin, game, std::filesystem::copy_options::overwrite_existing);

    ecs::registry reg;
    reg.register_component<ecs::Transform>();
    Loaded first;
    Loaded second;
    first.open(reg, plugin, "plugin");
    second.open(reg, game, "game");
    CHECK(counter_info(reg)->fields.size() == 1, "described again by the second one");
    reg.run_systems(0.1f);
    CHECK(value(reg, 0) == 1, "the system was added twice: counted %d", static_cast<int>(value(reg, 0)));
    second.close(reg, "game");
    CHECK(!is_loaded(game), "still in memory once closed");
    // The first one's own entity went with the others: another one, through
    // its functions.
    ecs::entity const e = reg.create_entity();
    CHECK(counter_info(reg), "gone with the second one");
    if (counter_info(reg)) {
        counter_info(reg)->add(reg, e);
        CHECK(value(reg, 0) == 0, "counted %d", static_cast<int>(value(reg, 0)));
    }
    first.close(reg, "plugin");
    CHECK(!is_loaded(plugin), "still in memory once closed");
    std::filesystem::remove(game);
}

void test_unloads(std::vector<std::string> const& files)
{
    for (std::string const& file : files) {
        void *library = dlopen(file.c_str(), RTLD_LAZY);
        CHECK(library, "%s", dlerror());
        if (!library)
            continue;
        dlclose(library);
        CHECK(!is_loaded(file), "%s stays in memory once closed", file.c_str());
    }
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s <fixture 1> <fixture 2> [library...]\n"
                    "Checks that libraries really go when unloaded. `ctest` gives the arguments.\n"
                    "Example: %s libreload_fixture_1.so libreload_fixture_2.so plugins/libphysics.so\n", argv[0], argv[0]);
        return 0;
    }
    if (argc < 3) {
        std::fprintf(stderr, "two fixtures needed, see --help\n");
        return 2;
    }
    test_reload(argv[1], argv[2]);
    test_shared_declarations(argv[1]);
    test_unloads({ argv + 3, argv + argc });
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
