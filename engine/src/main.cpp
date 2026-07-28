#include "Core.hpp"
#include "environment/MainParams.hpp"

int main(int ac, char **av, char **env)
{
    MainParams params(ac, av, env);
    Core app;
    app.run();
}
