#include "editor/EditorSystem.hpp"
#include "editor/OpenScenes.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/UiOverlay.hpp"
#include "graphics/WindowInfo.hpp"
#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder: the default layout; the side bar
#include <imgui_stdlib.h>
#include <utility>
#include <vector>

namespace editor {

namespace {

constexpr float kToolbarHeight = 36.0f;
// Its name is in editor.ini: another one for another default layout.
constexpr char const *kDockSpace = "level editor";

constexpr ImU32 kGreen = IM_COL32(90, 200, 90, 255);
constexpr ImU32 kRed = IM_COL32(225, 75, 65, 255);
constexpr ImU32 kGrey = IM_COL32(205, 205, 205, 255);

enum class Icon { Play, Pause, Step, Stop, Eject };

// The default font has no such glyphs.
void draw_icon(ImDrawList& list, Icon icon, ImVec2 at, float size, ImU32 color)
{
    auto const p = [&](float x, float y) { return ImVec2(at.x + x * size, at.y + y * size); };
    switch (icon) {
        case Icon::Play:
            list.AddTriangleFilled(p(0.1f, 0.0f), p(1.0f, 0.5f), p(0.1f, 1.0f), color);
            break;
        case Icon::Pause:
            list.AddRectFilled(p(0.1f, 0.0f), p(0.4f, 1.0f), color);
            list.AddRectFilled(p(0.6f, 0.0f), p(0.9f, 1.0f), color);
            break;
        case Icon::Step:
            list.AddTriangleFilled(p(0.0f, 0.0f), p(0.7f, 0.5f), p(0.0f, 1.0f), color);
            list.AddRectFilled(p(0.75f, 0.0f), p(1.0f, 1.0f), color);
            break;
        case Icon::Stop:
            list.AddRectFilled(p(0.05f, 0.05f), p(0.95f, 0.95f), color, 1.0f);
            break;
        case Icon::Eject:
            list.AddTriangleFilled(p(0.5f, 0.0f), p(1.0f, 0.6f), p(0.0f, 0.6f), color);
            list.AddRectFilled(p(0.0f, 0.75f), p(1.0f, 1.0f), color);
            break;
    }
}

}

EditorSystem::EditorSystem(ecs::registry& reg, bool standalone) : _reg(reg), _standalone(standalone) {}

EditorSystem::~EditorSystem()
{
    if (_open)
        close();
}

void EditorSystem::open(Session session)
{
    _open = true;
    _session = session;
    if (scenes::Scenes const *scenes = open_scenes(_reg))
        _edited = scenes->current();
    _paused = session != Session::None;
    possess(false);
}

void EditorSystem::close()
{
    _open = false;
    _session = Session::None;
    _possessed = false;
    _mouse_free = false;
    _paused = false;
    apply_mode();
    if (auto overlay = _reg.resource<renderer::UiOverlay>(); overlay.is_valid())
        overlay->clear_draws();
}

void EditorSystem::start(bool possessed)
{
    if (_session != Session::None)
        return;
    _session = Session::Editor;
    _paused = false;
    _reg.resource<ecs::EngineState>()->start_level = true;
    possess(possessed);
}

void EditorSystem::stop()
{
    if (_session == Session::None)
        return;
    _session = Session::None;
    _paused = false;
    {
        auto state = _reg.resource<ecs::EngineState>();
        state->start_level = false;
        state->library_requests.push_back({ ecs::LibraryRequest::Action::ReloadGame });
    }
    possess(false);
}

void EditorSystem::possess(bool possessed)
{
    _possessed = possessed;
    _mouse_free = false;
    if (!_possessed)
        _viewport.enter(_reg);
    apply_mode();
}

void EditorSystem::act(Action action)
{
    switch (action) {
        case Action::Play: start(true); break;
        case Action::Simulate: start(false); break;
        case Action::Stop: stop(); break;
        case Action::PauseOrResume:
            if (_session == Session::None)
                break;
            _paused = !_paused;
            // A paused game has no use for the mouse, the toolbar does.
            _mouse_free = _possessed && _paused;
            apply_mode();
            break;
        case Action::Step:
            if (_paused)
                ++_reg.resource<ecs::EngineState>()->frozen_steps;
            break;
        case Action::EjectOrPossess:
            if (_session == Session::None)
                break;
            _paused = _paused && _possessed;
            possess(!_possessed);
            break;
    }
}

void EditorSystem::apply_mode()
{
    bool const has_input = _open && (!_possessed || _mouse_free);
    if (auto overlay = _reg.resource<renderer::UiOverlay>(); overlay.is_valid()) {
        overlay->capture_keyboard = has_input;
        overlay->capture_mouse = has_input;
        // Set again by the viewport, every frame while out of the game.
        overlay->camera.reset();
        overlay->hide_2d = false;
        overlay->frame_2d.reset();
        overlay->hide_fog = false;
    }
    if (auto window = _reg.resource<renderer::WindowInfo>(); window.is_valid()) {
        if (has_input)
            window->cursor_override = renderer::WindowInfo::CursorMode::Visible;
        else
            window->cursor_override.reset();
    }
    if (auto state = _reg.resource<ecs::EngineState>(); state.is_valid()) {
        state->frozen = _open && (_session == Session::None || _paused);
        state->frozen_steps = 0;
        state->editing = _open && _session == Session::None;
    }
    if (_imgui)
        _imgui->release_input();
}

void EditorSystem::share_input(bool fed)
{
    if (_fed && !fed)
        _imgui->release_input();
    _fed = fed;
}

void EditorSystem::handle_shortcuts()
{
    using input::KeyCode;
    std::vector<input::KeyEvent> const keys = _reg.resource<renderer::UiOverlay>()->input.keys;
    for (auto const& event : keys) {
        if (event.key == KeyCode::LeftShift || event.key == KeyCode::RightShift)
            _shift = event.pressed;
        if (event.key == KeyCode::LeftAlt || event.key == KeyCode::RightAlt)
            _alt = event.pressed;
        if (!event.pressed)
            continue;

        if (event.key == KeyCode::F1 && !(_shift && _open)) {
            if (_open)
                close();
            else
                open(Session::Game);
            continue;
        }
        if (!_open)
            continue;

        if (event.key == KeyCode::F1 && _possessed) {
            _mouse_free = true;
            apply_mode();
        } else if (event.key == KeyCode::F2) {
            if (_session == Session::None) {
                start(true);
            } else {
                // Out of the game, to edit: it waits.
                _paused = _possessed;
                possess(!_possessed);
            }
        } else if (event.key == KeyCode::F8) {
            act(Action::EjectOrPossess);
        } else if (event.key == KeyCode::Pause) {
            act(Action::PauseOrResume);
        } else if (event.key == KeyCode::P && _alt) {
            act(Action::Play);
        } else if (event.key == KeyCode::S && _alt) {
            act(Action::Simulate);
        } else if (event.key == KeyCode::Escape && _session == Session::Editor
            && (_possessed || !ImGui::GetIO().WantTextInput)) {
            stop();
        }
    }
}

void EditorSystem::keep_scenes_if_reloading()
{
    auto const& requests = _reg.resource<ecs::EngineState>()->library_requests;
    if (std::ranges::all_of(requests, [](ecs::LibraryRequest const& request) {
            return request.action == ecs::LibraryRequest::Action::LoadPlugin;
        }))
        return;
    if (scenes::Scenes *scenes = open_scenes(_reg)) {
        for (auto const& open : scenes->all())
            if (open.scene->modified())
                open.scene->keep(_reg);
        // Editing, back to that scene; otherwise the game starts as usual.
        scenes->edit(_open && _session == Session::None ? std::optional(_edited) : std::nullopt);
    }
    // Its number may be another entity's after that.
    _selected.reset();
}

void EditorSystem::remember_selection()
{
    _selected_object.reset();
    if (!_selected || !_reg.is_entity_valid(*_selected))
        return;
    if (ecs::Scene const *scene = scene_of(_reg, *_selected))
        _selected_object = Object{ scene->path, _reg.get_components<ecs::SceneObject>()[*_selected]->id };
}

void EditorSystem::reselect()
{
    scenes::Scenes const *scenes = open_scenes(_reg);
    if (!scenes || scenes->changes() == _changes)
        return;
    _changes = scenes->changes();
    _selected.reset();
    if (!_selected_object)
        return;
    auto& objects = _reg.get_components<ecs::SceneObject>();
    for (auto const& open : scenes->all()) {
        if (open.scene->path != _selected_object->scene)
            continue;
        for (std::size_t const id : objects.used_indices())
            if (objects[id]->scene == open.scene->number() && objects[id]->id == _selected_object->id)
                _selected = _reg.entity_from_index(id);
    }
}

void EditorSystem::save_scenes()
{
    scenes::Scenes *scenes = open_scenes(_reg);
    if (!scenes)
        return;
    _save_error.clear();
    _saved = scenes->save(_reg, _save_error);
}

bool EditorSystem::any_modified() const
{
    scenes::Scenes const *scenes = open_scenes(_reg);
    return scenes && std::ranges::any_of(scenes->names(), [&](auto const& name) { return scenes->modified(_reg, name); });
}

// The one being edited, and the others to go to.
void EditorSystem::draw_scene_list()
{
    scenes::Scenes& scenes = *open_scenes(_reg);
    ImGui::BeginDisabled(_session != Session::None);
    ImGui::SetNextItemWidth(170.0f);
    if (ImGui::BeginCombo("##scene", scenes.current().c_str())) {
        for (std::string const& name : scenes.names()) {
            std::string const label = name + (scenes.modified(_reg, name) ? "*" : "");
            if (ImGui::Selectable(label.c_str(), name == scenes.current()) && name != scenes.current())
                scenes.open(name);
        }
        ImGui::Separator();
        if (ImGui::Selectable("New scene..."))
            _ask_new_scene = true;
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", _session == Session::None ? "The scene to edit" : "Stop the game first");
}

// Several at once: one over the other.
void EditorSystem::draw_scene_menu()
{
    scenes::Scenes *scenes = open_scenes(_reg);
    if (!scenes || !ImGui::BeginMenu("Scenes", _session == Session::None))
        return;
    if (ImGui::MenuItem("New scene..."))
        _ask_new_scene = true;
    ImGui::SeparatorText("Shown together");
    for (std::string const& name : scenes->names()) {
        bool const open = scenes->is_open(name);
        // The first one is what the others are over.
        if (ImGui::MenuItem(name.c_str(), nullptr, open, name != scenes->current())) {
            if (open)
                scenes->remove(name);
            else
                scenes->add(name);
        }
    }
    if (scenes->all().size() > 1) {
        ImGui::SeparatorText("New objects go to");
        for (auto const& open : scenes->all())
            if (ImGui::MenuItem((open.name + "##to").c_str(), nullptr, open.name == scenes->active_name()))
                scenes->activate(open.name);
    }
    ImGui::EndMenu();
}

void EditorSystem::draw_new_scene()
{
    constexpr char const *kTitle = "New scene";
    if (std::exchange(_ask_new_scene, false)) {
        _new_scene.clear();
        _new_scene_error.clear();
        ImGui::OpenPopup(kTitle);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, { 0.5f, 0.5f });
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    bool const entered = ImGui::InputTextWithHint("##name", "Its name", &_new_scene, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Checkbox("A copy of this one", &_copy_scene);
    if (!_new_scene_error.empty())
        ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, "%s", _new_scene_error.c_str());
    scenes::Scenes *scenes = open_scenes(_reg);
    if ((ImGui::Button("Create") || entered) && scenes && scenes->create(_new_scene, _copy_scene, _new_scene_error)) {
        scenes->open(_new_scene);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void EditorSystem::draw_menu_bar()
{
    if (!ImGui::BeginMainMenuBar())
        return;

    bool const can_save = active_scene(_reg);
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Save the scenes", "Ctrl S", false, can_save))
            save_scenes();
        ImGui::EndMenu();
    }
    draw_scene_menu();
    if (ImGui::BeginMenu("Play")) {
        bool const running = _session != Session::None;
        if (ImGui::MenuItem("Play", "Alt P", false, !running))
            _asked = Action::Play;
        if (ImGui::MenuItem("Simulate", "Alt S", false, !running))
            _asked = Action::Simulate;
        ImGui::Separator();
        if (ImGui::MenuItem(_paused ? "Resume" : "Pause", "Pause", false, running))
            _asked = Action::PauseOrResume;
        if (ImGui::MenuItem("One tick", nullptr, false, running && _paused))
            _asked = Action::Step;
        if (ImGui::MenuItem(_possessed ? "Eject" : "Possess", "F8", false, running))
            _asked = Action::EjectOrPossess;
        if (ImGui::MenuItem("Stop", _session == Session::Editor ? "Esc" : nullptr, false, running))
            _asked = Action::Stop;
        ImGui::EndMenu();
    }
    if (can_save && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))
        save_scenes();

    ImGui::Separator();
    ImGui::TextDisabled("%zu entities   tick %llu   %.0f FPS%s", _reg.alive_entity_count(),
        static_cast<unsigned long long>(_reg.resource<ecs::EngineState>()->tick),
        static_cast<double>(ImGui::GetIO().Framerate), _standalone ? "" : "   F1: close");
    ImGui::EndMainMenuBar();
}

void EditorSystem::draw_toolbar()
{
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 8.0f, 6.0f });
    bool const visible = ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up,
        kToolbarHeight, kFlags);
    ImGui::PopStyleVar();
    if (!visible) {
        ImGui::End();
        return;
    }
    float const height = ImGui::GetContentRegionAvail().y;
    float const width = ImGui::GetWindowWidth();

    if (scenes::Scenes const *scenes = open_scenes(_reg); scenes && !scenes->names().empty()) {
        bool const modified = any_modified();
        // Always as wide: what follows would move.
        if (ImGui::Button(modified ? "Save*" : "Save", { 56.0f, height }))
            save_scenes();
        ImGui::SetItemTooltip("All the scenes that were changed\nCtrl S");
        ImGui::SameLine();
        draw_scene_list();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        if (!_save_error.empty())
            ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, "Not saved: %s", _save_error.c_str());
        else if (!scenes->error().empty())
            ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, "Not opened: %s", scenes->error().c_str());
        else if (_saved && !modified)
            ImGui::TextColored({ 0.4f, 1.0f, 0.5f, 1.0f }, "Saved");
        else
            ImGui::TextUnformatted("");
    }

    struct Button {
        Action action;
        Icon icon;
        ImU32 color;
        char const *label;
        char const *tooltip;
        bool enabled = true;
    };
    std::vector<Button> buttons;
    if (_session == Session::None) {
        buttons = {
            { Action::Play, Icon::Play, kGreen, "Play", "Play the level (Alt P)" },
            { Action::Simulate, Icon::Play, kGrey, "Simulate", "Run it, seen through the free camera (Alt S)" },
        };
    } else {
        buttons = {
            { Action::PauseOrResume, _paused ? Icon::Play : Icon::Pause, _paused ? kGreen : kGrey,
                _paused ? "Resume" : "Pause", "Pause key" },
            { Action::Step, Icon::Step, kGrey, "Step", "One simulation tick, while paused", _paused },
            { Action::Stop, Icon::Stop, kRed, "Stop",
                _session == Session::Editor ? "Back to the level as it was edited (Esc)"
                                            : "Back to the level as it was edited" },
            { Action::EjectOrPossess, _possessed ? Icon::Eject : Icon::Play, kGrey, _possessed ? "Eject" : "Possess",
                _possessed ? "Fly around while it runs (F8)" : "Back into the game (F8)" },
        };
    }

    float const icon_size = ImGui::GetFontSize() * 0.85f;
    float const padding = ImGui::GetStyle().FramePadding.x + 6.0f;
    float const spacing = 4.0f;
    auto const width_of = [&](Button const& button) {
        return padding * 2.0f + icon_size + 6.0f + ImGui::CalcTextSize(button.label).x;
    };
    float total = -spacing;
    for (Button const& button : buttons)
        total += width_of(button) + spacing;

    ImDrawList& list = *ImGui::GetWindowDrawList();
    ImGui::SameLine((width - total) * 0.5f, 0.0f);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        Button const& button = buttons[i];
        if (i > 0)
            ImGui::SameLine(0.0f, spacing);
        ImVec2 const at = ImGui::GetCursorScreenPos();
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginDisabled(!button.enabled);
        if (ImGui::Button("##button", { width_of(button), height }))
            _asked = button.action;
        // Through the style, for a disabled button to be dimmed whole.
        draw_icon(list, button.icon, { at.x + padding, at.y + (height - icon_size) * 0.5f }, icon_size,
            ImGui::GetColorU32(button.color));
        list.AddText({ at.x + padding + icon_size + 6.0f, at.y + (height - ImGui::GetFontSize()) * 0.5f },
            ImGui::GetColorU32(ImGuiCol_Text), button.label);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", button.tooltip);
        ImGui::PopID();
    }

    char const *status = "Editing";
    if (_session != Session::None) {
        if (_possessed && _mouse_free)
            status = _paused ? "Paused" : "Click in the game to take the mouse back";
        else if (_possessed)
            status = _session == Session::Editor ? "Shift F1: mouse   F8: eject   Esc: stop" : "Shift F1: mouse   F2: edit";
        else
            status = _paused ? "Paused, out of the game" : "Simulating";
    }
    ImGui::SameLine(std::max(width - ImGui::CalcTextSize(status).x - 12.0f, 0.0f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", status);
    ImGui::End();
}

void EditorSystem::draw_dock_space()
{
    ImGuiID const dock_space = ImGui::GetID(kDockSpace);
    // No layout saved (editor.ini): as Unreal's, the level on the left, the
    // outliner on the right with the details under it.
    if (!ImGui::DockBuilderGetNode(dock_space)) {
        ImGui::DockBuilderAddNode(dock_space, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dock_space, ImGui::GetMainViewport()->WorkSize);
        ImGuiID center = dock_space;
        ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.26f, nullptr, &center);
        ImGuiID const top = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.4f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Outliner", top);
        ImGui::DockBuilderDockWindow("Details", right);
        ImGui::DockBuilderFinish(dock_space);
    }
    ImGui::DockSpaceOverViewport(dock_space, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
}

glm::vec4 EditorSystem::viewport_room() const
{
    ImGuiDockNode const *center = ImGui::DockBuilderGetCentralNode(ImGui::GetID(kDockSpace));
    ImVec2 const corner = center ? center->Pos : ImGui::GetMainViewport()->WorkPos;
    ImVec2 const size = center ? center->Size : ImGui::GetMainViewport()->WorkSize;
    return { corner.x, corner.y, size.x, size.y };
}

void EditorSystem::execute(float, Accessor, ecs::Command& command)
{
    using CursorMode = renderer::WindowInfo::CursorMode;
    auto resource = _reg.resource<renderer::UiOverlay>();
    if (!resource.is_valid() || !resource->supported)
        return;
    renderer::UiOverlay& overlay = *resource.operator->().operator->();

    if (!_imgui && (_standalone || _open))
        _imgui = std::make_unique<ImGuiBridge>();
    if (_standalone && !std::exchange(_started, true))
        open(Session::None);
    // What Stop comes back to, whatever scenes the game goes through. Before anything
    // below may stop it.
    if (scenes::Scenes const *scenes = open_scenes(_reg); scenes && _session == Session::None)
        _edited = scenes->current();
    handle_shortcuts();
    // The game's own "Quit" ends the session, not the editor. (The window's
    // close button is read after this, and does close it all.)
    if (auto state = _reg.resource<ecs::EngineState>(); _session == Session::Editor && state->should_stop) {
        state->should_stop = false;
        stop();
    }
    if (!_open) {
        keep_scenes_if_reloading();
        return;
    }
    if (!_imgui)
        _imgui = std::make_unique<ImGuiBridge>();

    reselect();
    if (_selected && !_reg.is_entity_valid(*_selected))
        _selected.reset();
    // Opened before the game's first picture.
    if (!_possessed && !_viewport.available())
        _viewport.enter(_reg);

    auto window = _reg.resource<renderer::WindowInfo>();
    // The game showing the cursor (its menus), the toolbar can be used too.
    bool const in_game = _possessed && !_mouse_free;
    bool const fed = !in_game || (window.is_valid() && window->cursor_mode == CursorMode::Visible);
    share_input(fed);

    float const dt = _reg.resource<ecs::EngineState>()->unscaled_delta_time;
    _imgui->begin_frame(overlay, dt, fed, !_possessed && _viewport.looking());
    draw_menu_bar();
    draw_toolbar();
    draw_dock_space();
    draw_new_scene();
    // In the game, the screen is the game's.
    if (!in_game) {
        _entities.draw(_reg, command, _selected);
        _inspector.draw(_reg, _selected);
    }
    if (!_possessed) {
        _viewport.draw(_reg, overlay, _selected, viewport_room(), dt);
        // Flying, the mouse turns the camera past the screen's edges.
        if (window.is_valid())
            window->cursor_override = _viewport.looking() ? CursorMode::Locked : CursorMode::Visible;
    }
    ImGuiIO const& io = ImGui::GetIO();
    bool const back_in_game = _possessed && _mouse_free && !_paused && !io.WantCaptureMouse
        && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (in_game) {
        overlay.capture_mouse = fed && io.WantCaptureMouse;
        overlay.capture_keyboard = fed && io.WantTextInput;
    }
    _imgui->end_frame(overlay);

    // Not from the buttons themselves: the frame had to be finished first.
    if (auto const action = std::exchange(_asked, std::nullopt))
        act(*action);
    else if (back_in_game)
        possess(true);
    remember_selection();
    keep_scenes_if_reloading();
}

}
