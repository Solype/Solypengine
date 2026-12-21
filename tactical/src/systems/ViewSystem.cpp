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
    auto& stance = sys.get<tactical::Stance>(level->player);
    camera->roll = stance ? stance->lean * 12.0f : 0.0f;
    // The weapon with it.
    drawn->rotation = tactical::controls::look_rotation(*input) * glm::angleAxis(glm::radians(camera->roll), glm::vec3(0.0f, -1.0f, 0.0f));
    if (auto& health = sys.get<tactical::Health>(level->player))
        for (auto [entity, overlay, rect] : sys.query<tactical::HurtOverlay, components2d::Rect>())
            rect.color = renderer::Color(0.7f, 0.0f, 0.0f, health->left <= 0.0f ? 0.45f : health->hurt * 0.35f);
    for (auto [entity, crosshair, box] : sys.query<tactical::Crosshair, ui::Box>())
        box.visible = weapon->aim < 0.5f && !level->paused;
}
