#include "ViewSystem.hpp"
#include "Controls.hpp"

void ViewSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto level = sys.resource<tactical::Level>();
    auto& input = sys.get<input::PlayerInput>(level->player);
    auto& weapon = sys.get<tactical::Weapon>(level->player);
    auto& camera = sys.get<components3d::Camera>(level->view);
    auto& drawn = sys.get<ecs::DrawnRotation>(level->view);
    if (!input || !weapon || !camera || !drawn)
        return;
    camera->pitch = input->axes[tactical::controls::kPitchAxis];
    camera->fov = glm::mix(70.0f, 48.0f, glm::smoothstep(0.0f, 1.0f, weapon->aim));
    drawn->rotation = tactical::controls::look_rotation(*input);
    for (auto [entity, crosshair, box] : sys.query<tactical::Crosshair, ui::Box>())
        box.visible = weapon->aim < 0.5f && !level->paused;
}
