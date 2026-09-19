#include "SpinnerSystem.hpp"
#include "ecs/Command.hpp"
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

SpinnerSystem::SpinnerSystem(ecs::entity spinner)
    : _spinner(spinner)
{
}

void SpinnerSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    auto &transform = sys_con.get<ecs::Transform>(_spinner);
    if (!transform)
        return;

    Quat delta = glm::angleAxis(glm::radians(90.0f * dt), Vec3(0.0f, 0.0f, 1.0f));
    transform->set_local_rotation(transform->get_local_rotation() * delta);
}
