#include "SoldierSystem.hpp"
#include "Controls.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include <algorithm>

void SoldierSystem::setup(ecs::SystemSetup& setup)
{
    setup.before<PhysicsSystem3D>();
}

void SoldierSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    using namespace tactical;
    auto const player = sys.resource<Level>()->player;
    auto& input = sys.get<input::PlayerInput>(player);
    auto& body = sys.get<physics::RigidBody3D>(player);
    auto& weapon = sys.get<Weapon>(player);
    if (!input || !body || !weapon || dt <= 0.0f)
        return;

    float const yaw = input->axes[controls::kYawAxis];
    glm::vec2 const forward{ std::cos(yaw), std::sin(yaw) };
    glm::vec2 const right{ -forward.y, forward.x };
    glm::vec2 wanted{ 0.0f };
    if (input->held(controls::kForward)) wanted += forward;
    if (input->held(controls::kBack)) wanted -= forward;
    if (input->held(controls::kRight)) wanted += right;
    if (input->held(controls::kLeft)) wanted -= right;
    if (glm::length(wanted) > 0.0f) {
        bool const slow = input->held(controls::kWalk) || weapon->aim > 0.5f;
        wanted = glm::normalize(wanted) * (slow ? 190.0f : 400.0f);
    }

    // At full speed in about a tenth of a second; hardly steered in the air.
    glm::vec2 const speed{ body->linear_velocity };
    glm::vec2 const change = wanted - speed;
    float const most = (body->grounded ? 4000.0f : 600.0f) * dt;
    float const needed = glm::length(change);
    glm::vec2 const now = needed <= most ? wanted : speed + change / needed * most;
    float vertical = body->linear_velocity.z;
    if (input->just_pressed(controls::kJump) && body->grounded)
        vertical = 320.0f;
    body->linear_velocity = { now.x, now.y, vertical };
}
