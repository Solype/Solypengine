#include "TerminalSystem.hpp"
#include "Dungeon.hpp"
#include "NetWorld.hpp"
#include "ecs/Command.hpp"
#include "graphics/Picking.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

// Farther than that from the eye, the terminal can't be used.
constexpr float kReach = 600.0f;
constexpr float kHealCooldown = 15.0f;

// Which entry's row a canvas pixel row falls in; -1 for none.
int entry_at(float y)
{
    for (int i = 0; i < bullethell::kTerminalEntries; ++i)
        if (std::abs(y - bullethell::terminal_entry_middle(i)) <= bullethell::kTerminalEntryStep * 0.5f)
            return i;
    return -1;
}

}

void TerminalSystem::activate(Accessor &sys_con, int entry)
{
    auto world = sys_con.resource<bullethell::World>();
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    if (!world.is_valid() || !controls.is_valid())
        return;
    // A client asks the server for what changes the shared world (the
    // camera pan is its own); the answer comes back in the snapshots.
    if (auto network = sys_con.resource<net::Network>(); network.is_valid() && network->is_client() && entry != 1) {
        std::uint8_t const request[] = { bullethell::kTerminalMessage, static_cast<std::uint8_t>(entry) };
        network->send(net::Channel::Reliable, request);
        return;
    }
    switch (entry) {
        case 0:
            // NightLightSystem turns the lights down.
            controls->night = !controls->night;
            break;
        case 1:
            controls->camera_pan = !controls->camera_pan;
            break;
        case 2:
            if (_heal_cooldown > 0.0f)
                break;
            if (auto &health = sys_con.get<bullethell::Health>(world->player); health && health->current < health->max) {
                health->current += 1;
                _heal_cooldown = kHealCooldown;
            }
            break;
        case 3:
            // EnemySpawnSystem drops robots while it's on.
            controls->auto_spawn = !controls->auto_spawn;
            break;
        case 4:
            // DungeonSystem builds it.
            controls->dungeon_seed = bullethell::random_dungeon_seed();
            break;
        default:
            break;
    }
}

void TerminalSystem::execute(float dt, Accessor sys_con, ecs::Command &)
{
    auto world = sys_con.resource<bullethell::World>();
    if (!world.is_valid())
        return;
    _heal_cooldown = std::max(0.0f, _heal_cooldown - dt);
    if (!world->terminal) {
        _using = false;
        return;
    }
    bullethell::TerminalEntities const entities = *world->terminal;

    // Where the cursor is, in screen pixels: from this frame's moves.
    if (auto cursor = sys_con.event<input::CursorMovedEvent>(); cursor.is_valid())
        for (auto const& moved : cursor->read())
            _cursor = { moved.x, moved.y };

    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto mouse = sys_con.resource<input::ButtonInput<input::MouseButton>>();
    bool const playing = flow.is_valid() && flow->phase == bullethell::Phase::Playing;
    bool const holding = playing && mouse.is_valid() && mouse->pressed(input::MouseButton::Right);

    // Using the terminal: cursor free, the player's controls off
    // (GameFlowSystem sets them back every frame; this runs after it).
    auto window = sys_con.resource<renderer::WindowInfo>();
    if (holding) {
        if (!_using && window.is_valid())
            // Freeing the cursor puts it back mid-window.
            _cursor = { window->width * 0.5f, window->height * 0.5f };
        if (window.is_valid())
            window->cursor_mode = renderer::WindowInfo::CursorMode::Visible;
        if (auto &bindings = sys_con.get<input::InputBindings>(world->player))
            bindings->enabled = false;
    }
    _using = holding;

    // The entry under the cursor. Edges are tracked here: ButtonInput's
    // just_pressed is already cleared by the time Update runs.
    int hovered = -1;
    auto view = sys_con.resource<renderer::CameraView>();
    auto &billboard = sys_con.get<components3d::Billboard>(entities.panel);
    auto &global = sys_con.get<ecs::GlobalTransform>(entities.panel);
    auto occluders = sys_con.resource<renderer::SceneOccluders>();
    if (holding && view.is_valid() && occluders.is_valid() && billboard && global) {
        renderer::CameraView const camera = *view.operator->().operator->();
        // Not through a wall (or a robot) in front of the screen.
        auto hit = renderer::pick_billboard(camera, _cursor, *billboard, *global, *occluders.operator->().operator->());
        if (hit && hit->distance <= kReach)
            hovered = entry_at(hit->uv.y * bullethell::kTerminalHeight);
    }
    bool const clicking = mouse.is_valid() && mouse->pressed(input::MouseButton::Left);
    if (clicking && !_was_clicking && hovered >= 0)
        activate(sys_con, hovered);
    _was_clicking = clicking;

    if (auto &highlight = sys_con.get<components2d::Visibility>(entities.highlight))
        highlight->visible = hovered >= 0;
    if (auto &transform = sys_con.get<ecs::Transform>(entities.highlight); transform && hovered >= 0)
        transform->set_local_position({ bullethell::kTerminalWidth * 0.5f, bullethell::terminal_entry_middle(hovered), 0.0f });

    // The entries' text, from the current state.
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    bool const night = controls.is_valid() && controls->night;
    bool const pan = !controls.is_valid() || controls->camera_pan;
    bool const dropping = controls.is_valid() && controls->auto_spawn;
    std::string const heal = _heal_cooldown > 0.0f
        ? "SOIN +1 PV   (" + std::to_string(static_cast<int>(std::ceil(_heal_cooldown))) + " s)"
        : "SOIN +1 PV   (pret)";
    char dungeon[32] = "DONJON      [AUCUN]";
    if (controls.is_valid() && controls->dungeon_seed != 0)
        std::snprintf(dungeon, sizeof dungeon, "DONJON      [%08X]", static_cast<unsigned>(controls->dungeon_seed));
    std::array<std::string, bullethell::kTerminalEntries> const contents{
        std::string("LUMIERE     ") + (night ? "[NUIT]" : "[JOUR]"),
        std::string("CAMERA 01   ") + (pan ? "[PANO]" : "[FIXE]"),
        heal,
        std::string("ROBOTS      ") + (dropping ? "[LARGAGE]" : "[ARRET]"),
        dungeon,
    };
    for (int i = 0; i < bullethell::kTerminalEntries; ++i)
        if (auto &text = sys_con.get<components2d::Text>(entities.entries[static_cast<std::size_t>(i)]))
            text->content = contents[static_cast<std::size_t>(i)];
}
