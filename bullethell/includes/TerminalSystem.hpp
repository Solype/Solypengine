#pragma once

#include "ArenaControls.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "World.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ecs/Declare.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "input/InputEvents.hpp"
#include "input/MouseButton.hpp"
#include "net/Network.hpp"

// An interactive in-world screen: a menu drawn into a render target
// (components2d::CanvasTarget) and shown on a Fixed Billboard on a stand
// left of the start. Hold the right mouse button to use it: the cursor is
// freed (the player stops moving and turning meanwhile), the entry under
// it lights up (renderer::pick_billboard: the mouse's ray through the
// CameraView resource, onto the billboard, gives the canvas pixel; not
// through a wall: the SceneOccluders resource), and a
// left click picks it. Entries: day/night, the security camera's pan,
// a heal on a cooldown, robots dropping in on their own, on or off
// (ArenaControls::auto_spawn), and a new dungeon (its seed is shown).
//
// An Update system, after GameFlowSystem (Game) has set the cursor and
// the bindings for the phase: it overrides them while the button is held.
SYSTEM(TerminalSystem,
    ecs::Components<ecs::RdComp<ecs::GlobalTransform, components3d::Billboard>,
        ecs::RWComp<ecs::Transform, components2d::Text, components2d::Visibility, bullethell::Health, input::InputBindings>>,
    ecs::Resources<bullethell::World, bullethell::GameFlow, bullethell::ArenaControls, renderer::CameraView, renderer::WindowInfo,
        input::ButtonInput<input::MouseButton>, renderer::SceneOccluders, net::Network>,
    ecs::Events<input::CursorMovedEvent>)
{
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

private:
    void activate(Accessor &sys_con, int entry);

    glm::vec2 _cursor{ 0.0f };
    bool _using = false;
    bool _was_clicking = false;
    float _heal_cooldown = 0.0f;
};
