#include "CameraFollowSystem.hpp"
#include "Controls.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"

void CameraFollowSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto world = sys_con.resource<bullethell::World>();
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!world.is_valid() || !flow.is_valid())
        return;
    auto &player_input = sys_con.get<input::PlayerInput>(world->player);
    if (!player_input)
        return;
    if (auto &camera = sys_con.get<components3d::Camera>(world->camera))
        camera->pitch = player_input->axes[bullethell::controls::kPitchAxis];
    if (auto &drawn = sys_con.get<ecs::DrawnRotation>(world->player)) {
        // Only then does the simulation follow the mouse too.
        drawn->enabled = flow->phase == bullethell::Phase::Playing;
        drawn->rotation = bullethell::player_rotation(player_input->axes[bullethell::controls::kYawAxis]);
    }
}
