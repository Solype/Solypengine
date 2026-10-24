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
        // headless: run without a renderer (see EngineState::headless).
        // renderer/game: plugins to load without prompting, by file name
        // ("libgraphics.dll") or bare name ("graphics"); "" to prompt.
        explicit Core(bool headless = false, std::string renderer = "", std::string game = "");
        void register_native_systems();
        void register_native_components();
        void register_native_resources();
        void register_native_events();

        // Picks a renderer from _available_renderers (prompting the user if
        // more than one was found) and loads it via DLLoader. Fatal if none
        // were found — the engine cannot run without one.
        void load_renderer();

        // Picks a game from _available_library (prompting the user if more
        // than one was found) and loads it via DLLoader. No-op if none
        // were found.
        void load_game();

        void run();

    private:
        // Called after every tick: PlayerInput::previous_buttons catches
        // up, and after the frame's first tick ButtonInput's edges are
        // cleared (`first_of_frame`).
        void end_tick(bool first_of_frame);

        // Scans `dir` for plugin libraries (.so, .dll on Windows), returning
        // their bare filenames.
        static std::vector<std::string> scan_for_libraries(std::string const& dir);

        // Picks one entry from `options`: `requested` if it names one,
        // otherwise prompts the user (numbered menu on stdin) if there is
        // more than one, falling back to the first when stdin has no more
        // input. Returns "" if options is empty.
        static std::string select_library(std::vector<std::string> const& options, std::string const& kind,
            std::string const& requested);

        // ----------- GLOB ----------- //
        std::vector<std::string> _available_library;
        std::vector<std::string> _available_renderers;
        std::string _requested_renderer;
        std::string _requested_game;

        // ----------- GAME ----------- //
        // _game_loader/_renderer_loader must outlive _game, _reg and
        // _renderer: their code (any ISystem a game registers into _reg,
        // GameInterface's own vtable, the loaded IRenderer itself) lives in
        // the dlopen'd library's mapped memory, which these loaders unmap
        // (dlclose) on destruction. Members are destroyed in reverse
        // declaration order, so both loaders are declared first here to be
        // destroyed last.
        DLLdr::DLLoader<GameInterface> _game_loader;
        DLLdr::DLLoader<renderer::IRenderer> _renderer_loader;
        std::unique_ptr<GameInterface> _game;
        ecs::registry _reg;
        std::unique_ptr<renderer::IRenderer> _renderer;

        size_t _my_online_id;
        bool _headless = false;
};
