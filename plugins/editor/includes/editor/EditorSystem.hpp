#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Registry.hpp"
#include "editor/EntityList.hpp"
#include "editor/ImGuiBridge.hpp"
#include "editor/Inspector.hpp"
#include <memory>
#include <optional>
#include <string>

namespace editor {

// The editor, over the running game. F1 opens and closes it. While it's
// open it takes the keyboard and the mouse; F2 hands them to the game and
// back, panels still showing.
//
// Update category: alone on the main thread, after the ticks and before
// the frame is drawn. That's what lets it go through the registry itself,
// and touch component types it doesn't know, instead of declaring them.
class EditorSystem : public ecs::BaseSystem<ecs::Components<>> {
public:
    explicit EditorSystem(ecs::registry& reg);
    // Gives the game its input, cursor and time back.
    ~EditorSystem() override;

    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys_con, ecs::Command& command) override;

private:
    void handle_shortcuts();
    void close();
    // Tells the engine who has the input, from _open and _game_has_input.
    void apply_capture();
    void draw_menu_bar();
    // Save button, Ctrl S, and how the last save went.
    void draw_scene_controls();
    void draw_dock_space();

    ecs::registry& _reg;
    // Made when first opened: a game played without it pays nothing.
    std::unique_ptr<ImGuiBridge> _imgui;
    EntityList _entities;
    Inspector _inspector;

    bool _open = false;
    bool _game_has_input = false;
    std::optional<ecs::entity> _selected;
    std::string _save_error;
    bool _saved = false;
};

}
