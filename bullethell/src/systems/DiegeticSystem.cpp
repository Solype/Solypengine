#include "DiegeticSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include <cmath>
#include <optional>
#include <string>

namespace {

// The security camera's pan, either way.
constexpr float kPanAngle = 30.0f;
constexpr float kPanSpeed = 0.35f; // radians of the pan's cycle a second

}

void DiegeticSystem::execute(float dt, Accessor sys_con, ecs::Command &)
{
    auto world = sys_con.resource<bullethell::World>();
    if (!world.is_valid())
        return;
    std::optional<bullethell::DiegeticEntities> const entities = world->diegetic;

    _time += dt;

    // Panning, on the game's clock (it stops on pause), unless the
    // terminal stopped it: then it holds where it was, and picks up from
    // there.
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    if (!controls.is_valid() || controls->camera_pan) {
        _pan_time += dt;
        if (entities)
            if (auto &transform = sys_con.get<ecs::Transform>(entities->camera))
                transform->set_local_rotation(bullethell::yaw(bullethell::security_camera_yaw() + kPanAngle * std::sin(_pan_time * kPanSpeed)));
    }

    // REC blinks once a second.
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (entities)
        if (auto &dot = sys_con.get<components2d::Circle>(entities->rec_dot))
            dot->color = std::fmod(_time, 1.0f) < 0.5f ? renderer::Color::from_rgba8(255, 60, 60) : renderer::Color(0.0f, 0.0f, 0.0f, 0.0f);

    if (auto stats = sys_con.resource<bullethell::Stats>(); stats.is_valid() && entities)
        if (auto &text = sys_con.get<components2d::Text>(entities->kills))
            text->content = "ROBOTS DETRUITS: " + std::to_string(stats->kills);

    // Enemy markers: only on living robots, only while playing (not over
    // the pause menu).
    bool const playing = flow.is_valid() && flow->phase == bullethell::Phase::Playing;
    renderer::Color const marker_color = bullethell::enemy_marker_text().color;
    for (auto [entity, text] : sys_con.query<components2d::Text>()) {
        if (!sys_con.get<bullethell::Enemy>(entity))
            continue;
        bool const shown = playing && !sys_con.get<bullethell::Dying>(entity);
        text.color = shown ? marker_color : renderer::Color(0.0f, 0.0f, 0.0f, 0.0f);
    }
}
