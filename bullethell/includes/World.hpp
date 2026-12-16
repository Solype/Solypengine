#pragma once

#include "Diegetic.hpp"
#include "Hud.hpp"
#include "Terminal.hpp"
#include "ecs/Entity.hpp"
#include "graphics/RenderId.hpp"

namespace bullethell {

// Resource: what on_init made that systems need to find again. Never
// changed after it.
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
    DiegeticEntities diegetic;
    TerminalEntities terminal;
};

}
