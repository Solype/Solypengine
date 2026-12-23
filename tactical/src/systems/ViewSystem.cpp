#include "ViewSystem.hpp"
#include "Controls.hpp"
#include <algorithm>
#include <cmath>

namespace {

// Degrees: the head stays straighter than the back (kLeanAngle).
constexpr float kLeanRoll = 18.0f;
constexpr float kVignette = 0.35f;

}

void ViewSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    auto level = sys.resource<tactical::Level>();
    for (auto [entity, lamp, light] : sys.query<tactical::Lamp, components3d::Light>()) {
        float const away = std::max(lamp.floor - level->ear.z, level->ear.z - lamp.floor - tactical::kStoreyHeight);
        float const lit = std::clamp(1.0f - away / 150.0f, 0.0f, 1.0f);
        light.intensity = lamp.intensity * lit;
        // Only so many are drawn: those that reach the view.
        light.range = lit > 0.0f ? lamp.range : 1.0f;
    }
    auto& input = sys.get<input::PlayerInput>(level->player);
    auto& weapon = sys.get<tactical::Weapon>(level->player);
    auto& camera = sys.get<components3d::Camera>(level->view);
    auto& drawn = sys.get<ecs::DrawnRotation>(level->view);
    if (!input || !weapon || !camera || !drawn)
        return;
    camera->pitch = input->axes[tactical::controls::kPitchAxis];
    float const aim = glm::smoothstep(0.0f, 1.0f, weapon->aim);
    tactical::Gun const& gun = tactical::gun_of(*weapon);
    // Dark around what a scope shows.
    if (auto environment = sys.resource<renderer::Environment>(); environment.is_valid())
        environment->vignette = glm::mix(kVignette, gun.fov < tactical::kScoped ? 1.0f : kVignette, aim);
    camera->fov = glm::mix(70.0f, gun.fov, aim);
    if (auto& bindings = sys.get<input::InputBindings>(level->player))
        bindings->mouse_axes = tactical::controls::look_axes(aim, gun.fov);
    auto& stance = sys.get<tactical::Stance>(level->player);
    // At every frame, the lean only at every tick.
    float const roll = stance ? stance->lean * kLeanRoll : 0.0f;
    camera->roll += (roll - camera->roll) * (1.0f - std::exp(-30.0f * dt));
    if (std::abs(roll - camera->roll) < 0.01f)
        camera->roll = roll;
    // The weapon with it, as much and the same way: the sights stay in line.
    drawn->rotation = tactical::controls::look_rotation(*input) * glm::angleAxis(glm::radians(camera->roll), glm::vec3(0.0f, 1.0f, 0.0f));
}
