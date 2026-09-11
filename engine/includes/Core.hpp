#pragma once

#include "ecs/ISystem.hpp"
#include "ecs/Registry.hpp"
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
        void run();

    private:
        // ----------- GLOB ----------- //
        bool _should_stop_game = false;
        std::vector<std::string> _available_library;

        std::unique_ptr<ecs::ISystem> _render_system;

        // ----------- GAME ----------- //
        ecs::registry _reg;
        std::unique_ptr<renderer::IRenderer> _renderer;

        size_t _my_online_id;
};
