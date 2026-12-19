#pragma once

#include "Diegetic.hpp"
#include "Hud.hpp"
#include "Terminal.hpp"
#include "ecs/Entity.hpp"
#include "graphics/RenderId.hpp"
#include <optional>
#include <string>

namespace bullethell {

// Resource: what the game's code made that systems need to find again.
// Never changed by them: on_init fills it, and `scene` and what comes after
// is changed between frames, when a scene opens.
struct World {
    // This machine's own.
    ecs::entity player;
    ecs::entity camera;
    // The world is the server's, this only shows it (NetWorld.hpp).
    bool client = false;
    // Registered up front, so they're loaded by the time the first robot
    // drops: Robot.glb, and shaders/dissolve.fs.
    renderer::AssetId robot_model{ 0 };
    renderer::AssetId dissolve_shader{ 0 };
    HudEntities hud;
    ecs::entity debug_text;
    // The scene that is open, and what it has (LevelRules).
    std::string scene;
    std::optional<DiegeticEntities> diegetic;
    std::optional<TerminalEntities> terminal;
};

}
