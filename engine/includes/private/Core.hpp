#pragma once

#include <string>
#include <vector>

class Core
{
    public:
        Core();
        void run();

    private:
        // ----------- GLOB ----------- //
        bool should_stop_game = false;
        std::vector<std::string> available_library;

        // ----------- GAME ----------- //
        size_t my_online_id;
};
