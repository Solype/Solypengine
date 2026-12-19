#pragma once

#include "ecs/Registry.hpp"
#include "editor/FreeCamera.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/UiOverlay.hpp"
#include <cstdint>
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
//
// The game's 2D (HUD, menus) is shown smaller, in a frame between the
// panels. Its elements are selected with a click, again for the one below,
// and pulled with the mouse.
class Viewport {
public:
    // Starts editing. The first time, the camera starts where the game's
    // is; after that, where it was left.
    void enter(ecs::registry& reg);

    // Between ImGui's NewFrame and Render, every frame while editing.
    // `room`: what the panels leave (x, y, width, height). Its toolbar goes
    // to the corner, the game's 2D is shown whole below it.
    void draw(ecs::registry& reg, renderer::UiOverlay& overlay, std::optional<ecs::entity>& selected,
        glm::vec4 room, float dt);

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

    // What is drawn on the screen itself (a button, a text), where it is in
    // the game's pixels.
    struct Flat {
        ecs::entity entity;
        glm::vec2 position;
        glm::vec2 size;
        int layer;
    };
    // One being pulled, by its middle of a click or a drag.
    struct Pulled {
        ecs::entity entity;
        glm::vec2 from;    // the cursor, in the game's pixels
        glm::vec2 start;   // what moves it, before
        bool moved = false;
        std::optional<ecs::entity> below; // selected instead if it didn't move
    };

    void control_camera(ecs::registry& reg, renderer::UiOverlay const& overlay, std::optional<ecs::entity> selected,
        float dt);
    void draw_toolbar(ecs::registry& reg, std::optional<ecs::entity>& selected);
    void find_markers(ecs::registry& reg);
    void draw_markers(ImDrawList& list, std::optional<ecs::entity> selected) const;
    void draw_colliders(ecs::registry& reg, ImDrawList& list, std::optional<ecs::entity> selected) const;
    void draw_selection(ecs::registry& reg, ImDrawList& list, ecs::entity selected) const;
    // Which 2D elements there are, and where the screen is shown.
    void find_flats(ecs::registry& reg, renderer::UiOverlay& overlay, std::optional<ecs::entity> selected, glm::vec4 room);
    void draw_flats(ImDrawList& list, std::optional<ecs::entity> selected) const;
    // Selecting and moving them. Whether they have the mouse.
    bool pull_flats(ecs::registry& reg, std::optional<ecs::entity>& selected);
    void move_flat(ecs::registry& reg, ecs::entity entity, glm::vec2 to) const;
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

    std::vector<Flat> _flats; // what is in front, first
    std::optional<Pulled> _pulled;
    glm::vec4 _screen{ 0.0f, 0.0f, 1.0f, 1.0f }; // where it is shown
    float _screen_zoom = 1.0f;
    // To show the 2D by itself when there is some to edit.
    std::optional<ecs::entity> _last_selected;
    std::optional<std::uint64_t> _scenes_seen;
};

// After something was moved by hand: asleep, it would hang in the air, and
// so would what rested on it. Those still held up go back to sleep by
// themselves. Nothing without the physics plugin.
void wake_bodies(ecs::registry& reg);

}
