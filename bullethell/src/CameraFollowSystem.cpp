#include "CameraFollowSystem.hpp"
#include "Controls.hpp"
#include "ecs/Command.hpp"

CameraFollowSystem::CameraFollowSystem(ecs::entity target, ecs::entity camera)
    : _target(target), _camera(camera)
{
}

void CameraFollowSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto &target_transform = sys_con.get<ecs::Transform>(_target);
    auto &camera_transform = sys_con.get<ecs::Transform>(_camera);
    if (!target_transform || !camera_transform)
        return;

    camera_transform->set_local_position(target_transform->get_local_position());
    camera_transform->set_local_rotation(target_transform->get_local_rotation());

    auto &target_input = sys_con.get<input::PlayerInput>(_target);
    auto &camera = sys_con.get<components3d::Camera>(_camera);
    if (target_input && camera)
        camera->pitch = target_input->axes[bullethell::controls::kPitchAxis];
}
