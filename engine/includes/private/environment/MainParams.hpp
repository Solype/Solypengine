#pragma once

#include <vector>
#include <string>
#include <unordered_map>

class MainParams
{
    public:
        MainParams(int ac, char **av, char **env);
        ~MainParams() = default;

    private:
        std::vector<std::string> av;
        std::unordered_map<std::string, std::string> env_map;
};
