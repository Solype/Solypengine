#pragma once

#include <functional>
#include "ecs/Registry.hpp"
#include "environment/loader/DLLoader.hpp"
#include "game/GameInterface.hpp"
#include "game/PluginInterface.hpp"
#include "game/SystemLibraries.hpp"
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
        // arguments: the command line (EngineState::arguments).
        explicit Core(bool headless = false, std::string renderer = "", std::string game = "",
            std::vector<std::string> arguments = {});
        void register_native_systems();
        void register_native_components();
        void register_native_resources();
        void register_native_events();

        // Picks a renderer from _available_renderers (prompting the user if
        // more than one was found) and loads it via DLLoader. Fatal if none
        // were found — the engine cannot run without one.
        void load_renderer();

        // Loads every plugin in ./plugins (load_plugin). A plugin that
        // fails to load, or whose dependencies can't be met, is skipped
        // with a message. Before load_game, so games can rely on them.
        void load_plugins();

        // Loads plugin `name` from ./plugins and calls its on_init, after
        // loading its dependencies the same way. true if it is loaded
        // (already was, or now). Once the main loop runs, finish_loads()
        // must follow, as process_library_requests does.
        bool load_plugin(std::string const& name);

        // Picks a game from _available_library (prompting the user if more
        // than one was found) and loads it via DLLoader. No-op if none
        // were found.
        void load_game();

        // Undoes load_game: deletes every entity, removes the systems,
        // resources, events and component types the game registered in its
        // on_init (registry::unload_owner), then closes its library. No-op
        // without a game. Between frames only.
        void unload_game();

        // What unload_plugin does with a game listing the plugin in
        // GameInterface::plugins.
        enum class GameUnload {
            // Unload the game first (unload_game).
            Unload,
            // Leave it running without the plugin: the game's systems
            // declaring the plugin's components go along with them (see
            // registry::unload_component), the others keep running. They
            // must check the plugin's resources and events with
            // is_valid(): those are gone too.
            Keep,
        };

        // Same for plugin `name` (bare name, "physics"), after unloading
        // the plugins listing it in their dependencies (with the same
        // `game` choice) and, per `game`, the game. Its entities' other
        // components stay. false if no such plugin is loaded.
        // `name` by value: callers pass elements of _plugin_names, which
        // this erases from.
        bool unload_plugin(std::string name, GameUnload game = GameUnload::Unload);

        // Unloads plugin `name` (unload_plugin, same `game` choice) and
        // loads it again from its file, then what unloading it took along:
        // the plugins depending on it, and the game. Loads it if it wasn't.
        // Every entity's components of its types are lost (they start over
        // empty), the game's whole world too when the game is reloaded.
        // On Windows a loaded .dll can't be rebuilt: to pick up a new
        // build, unload, rebuild, then load.
        bool reload_plugin(std::string const& name, GameUnload game = GameUnload::Unload);

        // Unloads the game and loads it again from its file (the one
        // load_game picked); loads it if it was unloaded. Its required
        // plugins are loaded first if they aren't.
        bool reload_game();

        void run();

    private:
        // Opens ./games/<file>, loads the plugins it requires and calls its
        // on_init. Remembers `file` for reload_game.
        bool open_game(std::string const& file);

        // Calls EngineState::between_frames, then forgets them.
        void run_between_frames();
        // `work`, behind a loading screen if it lasts: EngineState::loading_screen.
        void run_long(std::function<void()> const& work);

        // Carries out EngineState::library_requests, between two frames.
        void process_library_requests();

        // After loading plugins or a game once the main loop runs: lays the
        // systems out again and runs the new owners' Startup systems.
        void finish_loads();

#ifdef SOLYPENGINE_EDITOR_TOOLS
        // Between two frames: the game's systems rebuilt since
        // (SystemLibraries) replace the running ones.
        void refresh_systems();
#endif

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
        // The game's file in ./games, once picked: what reload_game loads.
        std::string _game_file;
        // Plugins whose dependencies are being loaded (cycle detection).
        std::vector<std::string> _plugins_loading;
        // Owners loaded since the last finish_loads.
        std::vector<std::string> _owners_loaded;

        // ----------- GAME ----------- //
        // _game_loader/_renderer_loader must outlive _game, _reg and
        // _renderer: their code (any ISystem a game registers into _reg,
        // GameInterface's own vtable, the loaded IRenderer itself) lives in
        // the dlopen'd library's mapped memory, which these loaders unmap
        // (dlclose) on destruction. Members are destroyed in reverse
        // declaration order, so the loaders are declared first here to be
        // destroyed last. Same for the plugins' loaders (_plugin_names,
        // _plugins and _plugin_loaders line up, in on_init order).
        std::vector<std::unique_ptr<DLLdr::DLLoader<PluginInterface>>> _plugin_loaders;
        DLLdr::DLLoader<GameInterface> _game_loader;
#ifdef SOLYPENGINE_EDITOR_TOOLS
        // After _game_loader: they link against the game.
        SystemLibraries _systems;
#endif
        DLLdr::DLLoader<renderer::IRenderer> _renderer_loader;
        std::vector<std::string> _plugin_names;
        std::vector<std::unique_ptr<PluginInterface>> _plugins;
        std::unique_ptr<GameInterface> _game;
        ecs::registry _reg;
        std::unique_ptr<renderer::IRenderer> _renderer;

        size_t _my_online_id;
        bool _headless = false;
        std::vector<std::string> _arguments;
};
