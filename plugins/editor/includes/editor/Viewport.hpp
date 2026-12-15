#pragma once

#include "ecs/Registry.hpp"
#include "editor/FreeCamera.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/UiOverlay.hpp"
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

struct ImDrawList;

namespace editor {

// The world between the panels, while editing: the free camera, what the
// game doesn't show (lights, cameras, colliders, hidden and empty
// entities), selecting with a click and moving with gizmos.
//
// Like Unreal's: right button held to look, and fly with the WASD keys
// (physical: ZQSD on AZERTY), E and Q up and down, the wheel for the
// speed; middle button to pan, wheel to move forward, F to go to the
// selection, W E R to move, turn, scale (Ctrl held: by steps).
class Viewport {
public:
    // Starts editing. The first time, the camera starts where the game's
    // is; after that, where it was left.
    void enter(ecs::registry& reg);

    // Between ImGui's NewFrame and Render, every frame while editing. Its
    // toolbar goes to `corner`.
    void draw(ecs::registry& reg, renderer::UiOverlay& overlay, std::optional<ecs::entity>& selected,
        glm::vec2 corner, float dt);

    // The right button is held over the world: the cursor is to be locked,
    // and the panels to ignore it.
    bool looking() const { return _looking; }
    // Whether there is a 3D view to fly in. Not before the game's first
    // picture: enter() again then.
    bool available() const { return _available; }
    FreeCamera const& camera() const { return _camera; }

private:
    enum class Tool { Move, Turn, Scale };

    // Something the game draws nothing for, as a clickable icon.
    struct Marker {
        enum class Kind { Light, Camera, Sound, Hidden, Empty };
        ecs::entity entity;
        Kind kind;
        glm::vec3 position;  // gameplay space
        glm::vec2 on_screen; // pixels
        float depth;
        glm::vec4 color;
    };

    void control_camera(ecs::registry& reg, renderer::UiOverlay const& overlay, std::optional<ecs::entity> selected,
        float dt);
    void draw_toolbar(ecs::registry& reg, std::optional<ecs::entity>& selected);
    void find_markers(ecs::registry& reg);
    void draw_markers(ImDrawList& list, std::optional<ecs::entity> selected) const;
    void draw_colliders(ecs::registry& reg, ImDrawList& list, std::optional<ecs::entity> selected) const;
    void draw_selection(ecs::registry& reg, ImDrawList& list, ecs::entity selected) const;
    // Whether the gizmo has the mouse.
    bool draw_gizmo(ecs::registry& reg, ImDrawList& list, ecs::entity selected);
    std::optional<ecs::entity> pick(ecs::registry& reg, glm::vec2 cursor) const;

    FreeCamera _camera;
    renderer::CameraView _view; // this frame's
    bool _placed = false;       // the camera, once
    bool _available = false;    // the game is in 3D
    bool _looking = false;
    bool _panning = false;
    float _speed = 300.0f; // world units per second

    Tool _tool = Tool::Move;
    bool _local_axes = true; // turned with the selection, or the world's
    bool _show_hidden = true;
    bool _show_colliders = true;
    bool _show_hud = false;
    bool _show_fog = false;

    std::vector<Marker> _markers;
};

// After something was moved by hand: asleep, it would hang in the air, and
// so would what rested on it. Those still held up go back to sleep by
// themselves. Nothing without the physics plugin.
void wake_bodies(ecs::registry& reg);

}
