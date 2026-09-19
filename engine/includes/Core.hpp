#pragma once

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
        // _game_loader must outlive both _game and _reg: _game's own vtable
        // and any ISystem it registered into _reg live in the dlopen'd
        // library's mapped memory, which _game_loader's destructor unmaps
        // (dlclose). Members are destroyed in reverse declaration order, so
        // _game_loader is declared first here to be destroyed last.
        DLLdr::DLLoader<GameInterface> _game_loader;
        std::unique_ptr<GameInterface> _game;
        ecs::registry _reg;
        std::unique_ptr<renderer::IRenderer> _renderer;

        size_t _my_online_id;
};
