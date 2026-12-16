#include "DebugOverlaySystem.hpp"
#include "ecs/Command.hpp"
#include <cstdio>
#include <cstring>

namespace {
// Frame times are averaged over this long before the readout refreshes:
// steady enough to read, still reacts within a fraction of a second.
constexpr float kAveragingWindow = 0.25f;
}

void DebugOverlaySystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto world = sys_con.resource<bullethell::World>();
    if (!world.is_valid())
        return;

    if (auto keys = sys_con.event<input::KeyEvent>(); keys.is_valid())
        for (auto const& key : keys->read())
            if (key.pressed && key.key == input::KeyCode::F3)
                _shown = !_shown;

    if (auto &vis = sys_con.get<components2d::Visibility>(world->debug_text))
        vis->visible = _shown;
    if (!_shown)
        return;

    auto state = sys_con.resource<ecs::EngineState>();
    if (state.is_valid()) {
        _window_time += state->unscaled_delta_time;
        ++_window_frames;
    }
    if (_window_time >= kAveragingWindow && _window_frames > 0) {
        _avg_frame_ms = _window_time * 1000.0f / static_cast<float>(_window_frames);
        _window_time = 0.0f;
        _window_frames = 0;
    }

    physics::PhysicsWorld3D::Stats physics_stats;
    if (auto world = sys_con.resource<physics::PhysicsWorld3D>(); world.is_valid())
        physics_stats = world->stats;

    char buffer[384];
    std::snprintf(buffer, sizeof(buffer),
        "%.0f FPS  (%.2f ms)\nEntités : %zu\nPhysique : %zu corps (%zu éveillés), %.2f ms\n%zu paires testées / %zu contacts",
        _avg_frame_ms > 0.0f ? 1000.0f / _avg_frame_ms : 0.0f, _avg_frame_ms,
        sys_con.entity_count(), physics_stats.bodies, physics_stats.awake, physics_stats.step_ms,
        physics_stats.candidate_pairs, physics_stats.contact_pairs);

    if (auto network = sys_con.resource<net::Network>(); network.is_valid() && network->mode() != net::Mode::Offline) {
        std::size_t replicated = 0;
        if (auto replication = sys_con.resource<net::Replication>(); replication.is_valid())
            replicated = replication->entity_count();
        net::NetworkSummary const summary = network->summary();
        std::size_t const used = std::strlen(buffer);
        if (summary.mode == net::Mode::Server)
            std::snprintf(buffer + used, sizeof(buffer) - used,
                "\nRéseau : serveur %s, %zu client(s), RTT max %.0f ms, pertes %.0f %%",
                summary.address.c_str(), summary.peers, summary.rtt_ms, summary.loss * 100.0f);
        else if (summary.state == "connected")
            std::snprintf(buffer + used, sizeof(buffer) - used,
                "\nRéseau : client %u sur %s, RTT %.0f ms, pertes %.0f %%",
                unsigned(summary.local_id), summary.address.c_str(), summary.rtt_ms, summary.loss * 100.0f);
        else
            std::snprintf(buffer + used, sizeof(buffer) - used, "\nRéseau : %s (%s)",
                summary.state == "connecting" ? "connexion" : "déconnecté", summary.address.c_str());
        if (summary.mode == net::Mode::Server || summary.state == "connected") {
            std::size_t const end = std::strlen(buffer);
            std::snprintf(buffer + end, sizeof(buffer) - end, "\n%zu entités répliquées", replicated);
        }
    }

    if (auto &text = sys_con.get<components2d::Text>(world->debug_text))
        text->content = buffer;
}
