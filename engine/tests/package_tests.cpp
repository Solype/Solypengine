// What a packaged game is made of (cmake/Package.cmake): everything it needs
// is in the executable. Linked like it, with this main instead. No window,
// and the game isn't started. Run by ctest, from a directory without any of
// the files.
#include "ecs/Declarations.hpp"
#include "environment/loader/DLLoader.hpp"
#include "game/GameInterface.hpp"
#include "game/PluginInterface.hpp"
#include "graphics/EmbeddedFiles.hpp"
#include "graphics/IRenderer.hpp"
#include "graphics/raylibrenderer/EmbeddedAssets.hpp"
#include "raylib.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

// What is known of bullethell's files is only checked in its package.
bool const kBulletHell = !std::strcmp(PACKAGED_GAME, "bullethell");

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

void test_libraries()
{
    auto const games = DLLdr::builtin_in("./games");
    CHECK(games.size() == 1, "%zu games", games.size());
    CHECK(DLLdr::builtin_in("./renderers").size() == 1, "not one renderer");
    if (games.empty())
        return;

    DLLdr::DLLoader<GameInterface> loader;
    // As when the game is loaded again.
    for (int round = 0; round < 2; ++round) {
        loader.open("./games/" + games[0]);
        auto const game = loader.getSym("starter");
        CHECK(game && !game->name.empty(), "no game");
        auto const plugins = DLLdr::builtin_in("./plugins");
        for (auto const& needed : game->plugins)
            CHECK(std::any_of(plugins.begin(), plugins.end(),
                [&](auto const& file) { return file.starts_with("lib" + needed + "."); }),
                "its plugin %s isn't in", needed.c_str());
        for (auto const& file : plugins) {
            DLLdr::DLLoader<PluginInterface> plugin;
            plugin.open("./plugins/" + file);
            CHECK(plugin.getSym("starter"), "no plugin in %s", file.c_str());
            CHECK(!plugin.find("solypengine_declarations"), "%s would add the game's systems", file.c_str());
        }

        auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(loader.find("solypengine_declarations"));
        CHECK(find, "nothing declared");
        std::vector<std::string> systems;
        for (auto const& system : find()->systems)
            systems.push_back(system.name());
        // Nothing refers to their files: left out, were they in a static library.
        if (kBulletHell)
            CHECK(std::count(systems.begin(), systems.end(), "EnemyAISystem") == 1, "not once among %zu", systems.size());
        std::size_t files = 0;
        for ([[maybe_unused]] auto const& file : std::filesystem::directory_iterator(SOURCE_DIRECTORY "/" PACKAGED_GAME "/src/systems"))
            ++files;
        CHECK(systems.size() == files, "%zu systems in %zu files", systems.size(), files);
    }
    DLLdr::DLLoader<renderer::IRenderer> renderer;
    renderer.open("./renderers/" + DLLdr::builtin_in("./renderers").at(0));
    CHECK(renderer.getSym("starter"), "no renderer");
}

void test_files()
{
    struct {
        char const *path;
        char const *source;
    } const files[] {
        { "./games/Robot.glb", "bullethell/Robot.glb" },
        { "./games/shaders/dissolve.fs", "bullethell/shaders/dissolve.fs" },
        { "./renderers/shaders/lit.vs", "graphics/shaders/lit.vs" },
        { "./renderers/shaders/lit_instanced.vs", "graphics/shaders/lit_instanced.vs" },
        { "./renderers/shaders/lit.fs", "graphics/shaders/lit.fs" },
        { "./renderers/shaders/depth.fs", "graphics/shaders/depth.fs" },
        { "./renderers/shaders/lighting.glsl", "graphics/shaders/lighting.glsl" },
    };
    for (auto const& file : files) {
        if (!kBulletHell && std::string_view(file.path).starts_with("./games/"))
            continue;
        std::ifstream in(std::string(SOURCE_DIRECTORY "/") + file.source, std::ios::binary);
        std::string const expected { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        auto const found = assets::find_embedded_file(file.path);
        CHECK(found && !expected.empty() && found->size() == expected.size()
                && !std::memcmp(found->data(), expected.data(), expected.size()),
            "%s isn't the file", file.path);
        CHECK(!FileExists(file.path), "%s is here: run this elsewhere", file.path);
        CHECK(renderer::asset_exists(file.path), "%s", file.path);
    }
    CHECK(!assets::find_embedded_file("./games/Nothing.glb"), "found what isn't");

    if (!kBulletHell) {
        CHECK(!assets::embedded_files_in("./games/" PACKAGED_GAME).empty(), "none of the game's files");
        return;
    }

    // Every scene, as the scenes plugin lists them.
    auto const scenes = assets::embedded_files_in("./games/scenes");
    std::size_t sources = 0;
    for (auto const& file : std::filesystem::directory_iterator(SOURCE_DIRECTORY "/bullethell/scenes")) {
        ++sources;
        std::ifstream in(file.path(), std::ios::binary);
        std::string const expected { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        auto const found = assets::find_embedded_file("./games/scenes/" + file.path().filename().string());
        CHECK(found && found->size() == expected.size() && !std::memcmp(found->data(), expected.data(), expected.size()),
            "%s isn't in", file.path().c_str());
    }
    CHECK(scenes.size() == sources, "%zu scenes listed, %zu files", scenes.size(), sources);
}

// Through raylib, as the renderer reads them.
void test_raylib()
{
    renderer::read_embedded_assets();
    char *text = nullptr;
    if (kBulletHell) {
        text = LoadFileText("./games/shaders/dissolve.fs");
        CHECK(text && std::strlen(text) == assets::find_embedded_file("./games/shaders/dissolve.fs")->size(), "not the text");
        UnloadFileText(text);
        int count = 0;
        ModelAnimation *animations = LoadModelAnimations("./games/Robot.glb", &count);
        CHECK(count > 0, "no animation in the robot");
        UnloadModelAnimations(animations, count);
    }
    int size = 0;
    CHECK(!LoadFileData("./games/Nothing.glb", &size), "read what isn't");
    // Files next to the game still work.
    { std::ofstream("beside.txt") << "beside"; }
    text = LoadFileText("beside.txt");
    CHECK(text && !std::strcmp(text, "beside"), "not read from the disk");
    UnloadFileText(text);
    std::remove("beside.txt");
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s\nChecks that a packaged game has everything in it.\nExample: ctest --test-dir build-package -R package\n", argv[0]);
        return 0;
    }
    SetTraceLogLevel(LOG_ERROR);
    test_libraries();
    test_files();
    test_raylib();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
