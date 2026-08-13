#include "Core.hpp"
#include "ecs/ThreadPool/ThreadPool.hpp"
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

int main(int ac, char **av, char **env)
{
    MainParams params(ac, av, env);
    Core app;
    app.run();
}
