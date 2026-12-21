#include "ViewSystem.hpp"
#include "Controls.hpp"
#include <cmath>

namespace {

// Degrees: the head stays straighter than the back (kLeanAngle).
constexpr float kLeanRoll = 18.0f;

}

void ViewSystem::execute(float dt, Accessor sys, ecs::Command&)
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
    // At every frame, the lean only at every tick.
    float const roll = stance ? stance->lean * kLeanRoll : 0.0f;
    camera->roll += (roll - camera->roll) * (1.0f - std::exp(-30.0f * dt));
    if (std::abs(roll - camera->roll) < 0.01f)
        camera->roll = roll;
    // The weapon with it, as much and the same way: the sights stay in line.
    drawn->rotation = tactical::controls::look_rotation(*input) * glm::angleAxis(glm::radians(camera->roll), glm::vec3(0.0f, 1.0f, 0.0f));
    if (auto& health = sys.get<tactical::Health>(level->player))
        for (auto [entity, overlay, rect] : sys.query<tactical::HurtOverlay, components2d::Rect>())
            rect.color = renderer::Color(0.7f, 0.0f, 0.0f, health->left <= 0.0f ? 0.45f : health->hurt * 0.35f);
    for (auto [entity, crosshair, box] : sys.query<tactical::Crosshair, ui::Box>())
        box.visible = weapon->aim < 0.5f && !level->paused;
    // Only while the sight is in front of the eye.
    for (auto [entity, reticle, box] : sys.query<tactical::Reticle, ui::Box>())
        box.visible = weapon->aim > 0.95f && weapon->tucked < 0.05f && weapon->swing <= 0.0f && !level->paused;
}
