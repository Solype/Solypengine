#include "Core.hpp"
#include "environment/MainParams.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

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
    Core app(params.has_flag("--headless"),
        params.get_option("--renderer"),
        params.get_option("--game"),
        params.arguments());
    app.run();
}
