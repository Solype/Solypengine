#include "CameraFollowSystem.hpp"
#include "Controls.hpp"
#include "ecs/Command.hpp"

void CameraFollowSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto world = sys_con.resource<bullethell::World>();
    if (!world.is_valid())
        return;
    auto &player_input = sys_con.get<input::PlayerInput>(world->player);
    auto &camera = sys_con.get<components3d::Camera>(world->camera);
    if (player_input && camera)
        camera->pitch = player_input->axes[bullethell::controls::kPitchAxis];
}
