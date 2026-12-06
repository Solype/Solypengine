#include "environment/MainParams.hpp"
#include <algorithm>
#include <string>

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

std::string MainParams::get_param(size_t ndx) const
{
    if (ndx >= av.size()) {
        return std::string();
    }
    return av[ndx];
}

bool MainParams::has_flag(std::string const &flag) const
{
    return std::find(av.begin() + (av.empty() ? 0 : 1), av.end(), flag) != av.end();
}

std::string MainParams::get_option(std::string const &name) const
{
    std::string const prefix = name + "=";

    for (size_t i = 1; i < av.size(); ++i) {
        if (av[i].starts_with(prefix))
            return av[i].substr(prefix.size());
    }
    return std::string();
}

std::string MainParams::get_env_variable(std::string const &key) const
{
    auto it = env_map.find(key);

    if (it == env_map.end()) {
        return std::string();
    }
    return it->second;
}

std::vector<std::string> MainParams::arguments() const
{
    if (av.empty())
        return {};
    return std::vector<std::string>(av.begin() + 1, av.end());
}
