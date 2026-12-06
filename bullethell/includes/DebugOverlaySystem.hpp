#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "components/components2d.hpp"
#include "input/InputEvents.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"

// F3 toggles a live engine readout in the top-right corner: FPS and real
// frame time (averaged over a short window, from EngineState's unscaled
// delta so it keeps measuring while the game is paused), live entity
// count, and the 3D physics workload (physics::PhysicsWorld3D::stats —
// bodies and how many are awake, pairs tested vs. actually touching, and
// the step's own time), and online (--server, --connect) the network:
// role, peers, RTT and loss (net::Network::summary). Runs once per frame
// (Update), so it counts frames, not simulation ticks.
class DebugOverlaySystem : public ecs::BaseSystem<
    ecs::Components<components2d::Text, components2d::Visibility>,
    ecs::Resources<ecs::EngineState, physics::PhysicsWorld3D, net::Network, net::Replication>,
    ecs::Events<input::KeyEvent>
> {
public:
    static ecs::entity create_entity(ecs::registry &reg, float screen_width);

    explicit DebugOverlaySystem(ecs::entity text);

    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _text;
    bool _shown = false;
    float _window_time = 0.0f;
    int _window_frames = 0;
    float _avg_frame_ms = 0.0f;
};
