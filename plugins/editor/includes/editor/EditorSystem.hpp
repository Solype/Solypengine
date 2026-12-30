#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Registry.hpp"
#include "editor/EntityList.hpp"
#include "editor/ImGuiBridge.hpp"
#include "editor/Inspector.hpp"
#include "editor/Viewport.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace editor {

// The editor, made to feel like Unreal's. Two ways in:
// - standalone (--editor, `./build.sh editor`): it's what opens, on the
//   level, nothing running. Play starts the game from it.
// - otherwise over the running game: F1 opens and closes it, F2 goes
//   between the game and the editor.
//
// Nothing playing, the level is edited: the simulation is frozen, the
// world seen through a free camera (Viewport), the keyboard and the mouse
// are the editor's. Playing, the game has them back, until ejected from
// (F8). Stop reloads the game: the level is as it was edited again,
// whatever happened in it.
//
// Update category: alone on the main thread, after the ticks and before
// the frame is drawn. That's what lets it go through the registry itself,
// and touch component types it doesn't know, instead of declaring them.
class EditorSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>> {
public:
    explicit EditorSystem(ecs::registry& reg, bool standalone = false);
    // Gives the game its input, cursor and time back.
    ~EditorSystem() override;

    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys_con, ecs::Command& command) override;

private:
    enum class Session {
        None,   // the level is being edited
        Editor, // played from here
        Game,   // the game was running, the editor opened over it
    };
    enum class Action { Play, Simulate, PauseOrResume, Step, Stop, EjectOrPossess };

    void handle_shortcuts();
    void open(Session session);
    void close();
    void act(Action action);
    void start(bool possessed);
    void stop();
    // Into the game, or out of it with the free camera.
    void possess(bool possessed);
    // Tells the engine who has the input, the screen and the time, from
    // the members below.
    void apply_mode();
    // What ImGui is told of the input, while the game has it.
    void share_input(bool fed);
    // The game is about to be reloaded, by Stop or by itself: what was
    // being edited must come back with it.
    void keep_scenes_if_reloading();
    // Other entities now (another scene, the game reloaded): the object that
    // was selected, if it's still there.
    void reselect();
    void remember_selection();

    void draw_menu_bar();
    // Save and the scenes, the Play controls in the middle, what is going on.
    void draw_toolbar();
    void draw_scene_list();
    void draw_scene_menu();
    void draw_new_scene();
    void save_scenes();
    bool any_modified() const;
    void draw_dock_space();
    // The top left corner of what the panels leave free.
    glm::vec4 viewport_room() const;

    ecs::registry& _reg;
    bool const _standalone;
    // Made when first opened: a game played without it pays nothing.
    std::unique_ptr<ImGuiBridge> _imgui;
    EntityList _entities;
    Inspector _inspector;
    Viewport _viewport;

    bool _started = false; // standalone: opened by itself, once
    bool _open = false;
    Session _session = Session::None;
    bool _possessed = false;  // the game has the camera and the input
    bool _mouse_free = false; // possessed, but the input is the editor's for now
    bool _paused = false;
    bool _fed = true; // ImGui had the input last frame
    bool _shift = false;
    bool _alt = false;
    std::optional<Action> _asked; // while drawing

    std::optional<ecs::entity> _selected;
    struct Object {
        std::string scene; // its path
        std::uint32_t id;
    };
    std::optional<Object> _selected_object; // what it was made from
    std::uint64_t _changes = 0; // Scenes::changes, as of _selected
    std::string _edited; // the scene to come back to when the game stops
    bool _ask_new_scene = false;
    std::string _new_scene;
    bool _copy_scene = true;
    std::string _new_scene_error;
    std::string _save_error;
    bool _saved = false;
};

}
