#pragma once

#include "ecs/ISystem.hpp"
#include "ecs/Registry.hpp"
#include "environment/loader/DLLoader.hpp"
#include "game/GameInterface.hpp"
#include "graphics/IRenderer.hpp"
#include <memory>
#include <string>
#include <vector>

class Core
{
    public:
        Core();
        void register_native_systems();
        void register_native_components();
        void register_native_resources();

        // Picks a game from _available_library (prompting the user if more
        // than one was found) and loads it via DLLoader. No-op if none
        // were found.
        void load_game();

        void run();

    private:
        // ----------- GLOB ----------- //
        std::vector<std::string> _available_library;

        // ----------- GAME ----------- //
        ecs::registry _reg;
        std::unique_ptr<renderer::IRenderer> _renderer;
        DLLdr::DLLoader<GameInterface> _game_loader;
        std::unique_ptr<GameInterface> _game;

        size_t _my_online_id;
};
