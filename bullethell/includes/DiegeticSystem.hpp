#pragma once

#include "Enemy.hpp"
#include "ArenaControls.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/RenderId.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "components/GlobalTransform.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "input/InputEvents.hpp"
#include "input/MouseButton.hpp"
#include <array>


// The arena's diegetic UI: information shown in the world itself rather
// than on the flat HUD (HudSystem).
//
// - A security camera (a components3d::Camera rendering into a render
//   target, assets::RenderTargetAsset) slowly panning over the start area.
//   Its feed plays on a monitor next to the start (a Fixed
//   components3d::Billboard) and on the crate at the top of the pyramid
//   (components3d::Material::texture), with a 2D overlay drawn into the
//   same target (components2d::CanvasTarget): the camera's name, a
//   blinking REC and the kill count.
// - Signs floating in the world (components3d::Text3D): over the
//   pyramid, over the monitor.
// - A marker over each enemy, on the HUD but pinned to the robot
//   (components2d::WorldAnchor, added by EnemySpawnSystem) — shown only
//   while playing.
//
// The entities are created once (create_entities, from on_init); every
// frame this pans the camera and rewrites the overlay.
class DiegeticSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, components2d::Text, components2d::Circle, bullethell::Enemy, bullethell::Dying>,
    ecs::Resources<bullethell::Stats, bullethell::GameFlow, bullethell::ArenaControls>
> {
public:
    struct Entities {
        ecs::entity camera;
        ecs::entity kills;
        ecs::entity rec_dot;
        // The camera's render target: the pyramid's top crate shows it.
        renderer::AssetId feed{ 0 };
    };

    static Entities create_entities(ecs::registry &reg);

    explicit DiegeticSystem(Entities entities);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

private:
    Entities _entities;
    float _time = 0.0f;
    float _pan_time = 0.0f;
    int _shown_kills = -1;
};

namespace bullethell {

// The marker EnemySpawnSystem pins over each robot: what to give the
// enemy entity (a Text, with a WorldAnchor placing it on screen).
components2d::Text enemy_marker_text();
components2d::WorldAnchor enemy_marker_anchor();

}

// An interactive in-world screen: a menu drawn into a render target
// (components2d::CanvasTarget) and shown on a Fixed Billboard on a stand
// left of the start. Hold the right mouse button to use it: the cursor is
// freed (the player stops moving and turning meanwhile), the entry under
// it lights up (renderer::pick_billboard: the mouse's ray through the
// CameraView resource, onto the billboard, gives the canvas pixel; not
// through a wall: the SceneOccluders resource), and a
// left click picks it. Entries: day/night, the security camera's pan,
// a heal on a cooldown, and dropping a robot (automatic spawning is off
// for now, see ArenaControls::auto_spawn).
//
// An Update system, after GameFlowSystem (Game) has set the cursor and
// the bindings for the phase: it overrides them while the button is held.
class TerminalSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, ecs::GlobalTransform, components2d::Text, components2d::Visibility,
        components3d::Billboard, components3d::Light, bullethell::Health, input::InputBindings>,
    ecs::Resources<bullethell::GameFlow, bullethell::ArenaControls, renderer::CameraView, renderer::WindowInfo,
        input::ButtonInput<input::MouseButton>, renderer::SceneOccluders>,
    ecs::Events<input::CursorMovedEvent>
> {
public:
    static constexpr int kEntryCount = 4;

    struct Entities {
        ecs::entity panel;
        ecs::entity highlight;
        std::array<ecs::entity, kEntryCount> entries;
    };

    static Entities create_entities(ecs::registry &reg);

    // `sun`, `ambient`: the lights day/night changes.
    TerminalSystem(Entities entities, ecs::entity player, ecs::entity sun, ecs::entity ambient);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

private:
    void activate(Accessor &sys_con, int entry);

    Entities _entities;
    ecs::entity _player;
    ecs::entity _sun;
    ecs::entity _ambient;
    glm::vec2 _cursor{ 0.0f };
    bool _using = false;
    bool _was_clicking = false;
    float _heal_cooldown = 0.0f;
};
