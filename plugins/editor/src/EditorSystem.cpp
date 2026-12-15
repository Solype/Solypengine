#include "editor/EditorSystem.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/UiOverlay.hpp"
#include "graphics/WindowInfo.hpp"
#include "scene/Scene.hpp"
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder: the default layout

namespace editor {

EditorSystem::EditorSystem(ecs::registry& reg) : _reg(reg) {}

EditorSystem::~EditorSystem()
{
    if (_open)
        close();
}

void EditorSystem::close()
{
    _open = false;
    _game_has_input = false;
    apply_capture();
    if (auto overlay = _reg.resource<renderer::UiOverlay>(); overlay.is_valid())
        overlay->clear_draws();
    if (auto state = _reg.resource<ecs::EngineState>(); state.is_valid()) {
        state->frozen = false;
        state->frozen_steps = 0;
    }
}

void EditorSystem::apply_capture()
{
    bool const captured = _open && !_game_has_input;
    if (auto overlay = _reg.resource<renderer::UiOverlay>(); overlay.is_valid()) {
        overlay->capture_keyboard = captured;
        overlay->capture_mouse = captured;
    }
    if (auto window = _reg.resource<renderer::WindowInfo>(); window.is_valid()) {
        if (captured)
            window->cursor_override = renderer::WindowInfo::CursorMode::Visible;
        else
            window->cursor_override.reset();
    }
    if (_imgui)
        _imgui->release_input();
}

void EditorSystem::handle_shortcuts()
{
    std::vector<input::KeyEvent> const keys = _reg.resource<renderer::UiOverlay>()->input.keys;
    for (auto const& event : keys) {
        if (!event.pressed)
            continue;
        if (event.key == input::KeyCode::F1) {
            if (_open) {
                close();
            } else {
                _open = true;
                apply_capture();
            }
        } else if (event.key == input::KeyCode::F2 && _open) {
            _game_has_input = !_game_has_input;
            apply_capture();
        }
    }
}

void EditorSystem::draw_scene_controls()
{
    auto scene = _reg.resource<ecs::Scene>();
    if (!scene.is_valid())
        return;

    ImGui::Separator();
    bool const can_save = !scene->path.empty();
    ImGui::BeginDisabled(!can_save);
    bool save = ImGui::SmallButton(scene->modified() ? "Save*" : "Save");
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", can_save ? (scene->path + "\nCtrl S").c_str() : "The game gave its scene no file");
    save = save || (can_save && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S));
    if (save) {
        _save_error.clear();
        _saved = scene->save(_save_error);
    }
    if (_saved && !scene->modified())
        ImGui::TextColored({ 0.4f, 1.0f, 0.5f, 1.0f }, "Saved%s%s", scene->saved_note.empty() ? "" : ": ",
            scene->saved_note.c_str());
    if (!_save_error.empty())
        ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, "Not saved: %s", _save_error.c_str());
}

void EditorSystem::draw_menu_bar()
{
    if (!ImGui::BeginMainMenuBar())
        return;

    auto state = _reg.resource<ecs::EngineState>();
    bool const frozen = state->frozen;
    if (ImGui::SmallButton(frozen ? "Resume" : "Pause")) {
        state->frozen = !frozen;
        state->frozen_steps = 0;
    }
    ImGui::BeginDisabled(!frozen);
    if (ImGui::SmallButton("Step"))
        ++state->frozen_steps;
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("One simulation tick");
    draw_scene_controls();

    ImGui::Separator();
    ImGui::Text("tick %llu", static_cast<unsigned long long>(state->tick));
    ImGui::Separator();
    ImGui::Text("%zu entities", _reg.alive_entity_count());
    ImGui::Separator();
    ImGui::Text("%.0f FPS", static_cast<double>(ImGui::GetIO().Framerate));
    ImGui::Separator();
    if (_game_has_input)
        ImGui::TextColored({ 0.4f, 1.0f, 0.5f, 1.0f }, "Input: game (F2: editor)");
    else
        ImGui::TextUnformatted("Input: editor (F2: game)");
    ImGui::Separator();
    ImGui::TextDisabled("F1: close");
    ImGui::EndMainMenuBar();
}

void EditorSystem::draw_dock_space()
{
    ImGuiID const dock_space = ImGui::GetID("editor");
    // No layout saved (editor.ini): entities on the left, inspector on the
    // right, the game in between.
    if (!ImGui::DockBuilderGetNode(dock_space)) {
        ImGui::DockBuilderAddNode(dock_space, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dock_space, ImGui::GetMainViewport()->WorkSize);
        ImGuiID center = dock_space;
        ImGuiID const left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.2f, nullptr, &center);
        ImGuiID const right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.33f, nullptr, &center);
        ImGui::DockBuilderDockWindow("Entities", left);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderFinish(dock_space);
    }
    ImGui::DockSpaceOverViewport(dock_space, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
}

void EditorSystem::execute(float, Accessor, ecs::Command& command)
{
    auto overlay = _reg.resource<renderer::UiOverlay>();
    if (!overlay.is_valid() || !overlay->supported)
        return;
    handle_shortcuts();
    if (!_open)
        return;

    if (_selected && !_reg.is_entity_valid(*_selected))
        _selected.reset();
    if (!_imgui)
        _imgui = std::make_unique<ImGuiBridge>();

    float const dt = _reg.resource<ecs::EngineState>()->unscaled_delta_time;
    _imgui->begin_frame(*overlay.operator->().operator->(), dt, !_game_has_input);
    draw_menu_bar();
    draw_dock_space();
    _entities.draw(_reg, command, _selected);
    _inspector.draw(_reg, _selected);
    _imgui->end_frame(*overlay.operator->().operator->());
}

}
