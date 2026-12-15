#include "Core.hpp"
#include "environment/MainParams.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

void rndm_task()
{
    size_t rnd = rand() % 10;
    std::this_thread::sleep_for(std::chrono::seconds(rnd));
    printf("i slept for %lu secs !\n", rnd);

}

#ifndef NDEBUG
// Debug builds run under ASan (engine/CMakeLists.txt): write every report to
// ./asan.<pid>, so a rare crash at exit is never lost. ASAN_OPTIONS overrides.
extern "C" const char *__asan_default_options()
{
    return "log_path=asan";
}
#endif

int main(int ac, char **av, char **env)
{
    MainParams params(ac, av, env);
    // --headless: no renderer, no window — the simulation alone, at
    // EngineState::fixed_delta_time (a dedicated server).
    // --renderer=<name> / --game=<name>: pick a plugin without the prompt
    // (needed when stdin is not a console), e.g. --renderer=graphics.
    // The whole command line also goes to the plugins (EngineState::
    // arguments): --server, --connect=host and the network plugin's others.
    std::string renderer = params.get_option("--renderer");
    std::vector<std::string> arguments = params.arguments();
#ifdef SOLYPENGINE_EDITOR_TOOLS
    // --editor: opens in the editor plugin instead of in the game, with the
    // renderer that can draw it unless told otherwise. `./build.sh editor`
    // makes an engine that always does.
    bool editor = params.has_flag("--editor");
#ifdef SOLYPENGINE_EDITOR_BUILD
    if (!editor)
        arguments.push_back("--editor");
    editor = true;
#endif
    if (editor && renderer.empty())
        renderer = "graphics";
#endif

    Core app(params.has_flag("--headless"), renderer, params.get_option("--game"), arguments);
    app.run();
}
