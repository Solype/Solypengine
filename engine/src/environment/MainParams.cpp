#include "private/environment/MainParams.hpp"
#include <iostream>

MainParams::MainParams(int ac, char **av, char **env)
{
    std::vector<std::string> cpp_env;

    for (int i = 0; i < ac; ++i) {
        this->av.emplace_back(av[i]);
    }
    while (*env != nullptr) {
        cpp_env.emplace_back(*env);
        env += 1;
    }
    for (auto &it : cpp_env) {
        size_t ndx = it.find_first_of('=');
        this->env_map.emplace(
            it.substr(0, ndx),
            it.substr(ndx + 1, it.length())
        );
    }
}
