#pragma once

#include <vector>
#include <string>
#include <unordered_map>

class MainParams
{
    public:
        MainParams(int ac, char **av, char **env);
        ~MainParams() = default;

        std::string get_param(size_t ndx) const;
        // True if `flag` (e.g. "--headless") is one of the arguments.
        bool has_flag(std::string const &flag) const;
        std::string get_env_variable(std::string const &key) const;
    private:
        std::vector<std::string> av;
        std::unordered_map<std::string, std::string> env_map;
};
