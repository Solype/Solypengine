#pragma once

#include <memory>
#include <unordered_set>
#include <vector>

class Core
{
    public:
        Core();
        void Run();

    private:
        // ----------- GLOB ----------- // 
        bool should_stop_game = false;
        std::vector<std::string> available_library;

        // ----------- GAME ----------- //
        size_t my_online_id;
};
