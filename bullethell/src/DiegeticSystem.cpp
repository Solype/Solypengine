#include "DiegeticSystem.hpp"
#include "NetWorld.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "graphics/Picking.hpp"
#include "graphics/components3d.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <string>

namespace {

// The security camera: high on a pole left of the start, looking over it
// toward the pyramid, panning kPanAngle degrees either way.
constexpr glm::vec3 kCameraPosition{ -150.0f, 120.0f, 90.0f };
constexpr float kPanAngle = 30.0f;
constexpr float kPanSpeed = 0.35f; // radians of the pan's cycle a second

// The monitor showing its feed: right of the start, turned toward it.
constexpr glm::vec3 kMonitorPosition{ 95.0f, -95.0f, 0.0f };

// The feed's size, in pixels: 16:9.
constexpr int kFeedWidth = 320;
constexpr int kFeedHeight = 180;

renderer::Color const kMarkerColor = renderer::Color::from_rgba8(255, 90, 60);

// The yaw (degrees, around gameplay z) that turns an entity's forward
// (-local Y) toward gameplay direction `d`.
float yaw_toward(glm::vec2 d)
{
    return glm::degrees(std::atan2(d.x, -d.y));
}

glm::quat yaw(float degrees)
{
    return glm::angleAxis(glm::radians(degrees), glm::vec3{ 0.0f, 0.0f, 1.0f });
}

ecs::entity make_entity(ecs::registry &reg, glm::vec3 position, std::optional<ecs::entity> parent = std::nullopt,
    float yaw_degrees = 0.0f)
{
    ecs::entity e = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(e)._parent = parent;
    auto &transform = reg.emplace_component<ecs::Transform>(e);
    transform.set_local_position(position);
    transform.set_local_rotation(yaw(yaw_degrees));
    return e;
}

// 2D text drawn into the feed (its pixels, origin top-left).
ecs::entity make_feed_text(ecs::registry &reg, renderer::AssetId feed, glm::vec2 at, float size,
    renderer::Color color, std::string content)
{
    ecs::entity e = make_entity(reg, { at.x, at.y, 0.0f });
    auto &text = reg.emplace_component<components2d::Text>(e);
    text.content = std::move(content);
    text.size = size;
    text.color = color;
    reg.emplace_component<components2d::CanvasTarget>(e).target = feed;
    return e;
}

float camera_yaw()
{
    return yaw_toward(glm::vec2{ 0.0f, -150.0f } - glm::vec2{ kCameraPosition });
}

}

DiegeticSystem::Entities DiegeticSystem::create_entities(ecs::registry &reg)
{
    renderer::AssetId feed{ 0 };
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid())
        feed = store->register_asset<assets::RenderTargetAsset>(std::string("security-camera"), kFeedWidth, kFeedHeight);

    renderer::Color const metal = renderer::Color::from_rgba8(70, 74, 84);
    renderer::Color const dark = renderer::Color::from_rgba8(24, 26, 32);

    // --- The security camera --- first-person (distance 0): it sees from
    // its own position, the way it faces.
    ecs::entity const camera = make_entity(reg, kCameraPosition, std::nullopt, camera_yaw());
    auto &lens = reg.emplace_component<components3d::Camera>(camera);
    lens.distance = 0.0f;
    lens.pitch = 18.0f;
    lens.fov = 55.0f;
    lens.far_plane = 1200.0f;
    lens.target = feed;
    // Its housing, just behind the lens (forward is -local Y), and its
    // pole down to the ground.
    ecs::entity const housing = make_entity(reg, { 0.0f, 9.0f, -4.0f }, camera);
    reg.emplace_component<components3d::Cuboid>(housing, glm::vec3{ 8.0f, 8.0f, 16.0f }, metal, 0.6f);
    ecs::entity const pole = make_entity(reg, { kCameraPosition.x, kCameraPosition.y, 0.0f });
    reg.emplace_component<components3d::Cuboid>(pole, glm::vec3{ 4.0f, kCameraPosition.z - 4.0f, 4.0f }, metal, 0.3f);

    // --- Its overlay, drawn into the feed over the picture ---
    make_feed_text(reg, feed, { 10.0f, 10.0f }, 20.0f, renderer::Color::White, "CAM 01");
    make_feed_text(reg, feed, { 244.0f, 10.0f }, 20.0f, renderer::Color::from_rgba8(255, 60, 60), "REC");
    ecs::entity const kills = make_feed_text(reg, feed, { 10.0f, 150.0f }, 20.0f,
        renderer::Color::from_rgba8(255, 210, 60), "");
    ecs::entity const rec_dot = make_entity(reg, { 296.0f, 19.0f, 0.0f });
    reg.emplace_component<components2d::Circle>(rec_dot, 6.0f, renderer::Color::from_rgba8(255, 60, 60));
    reg.emplace_component<components2d::CanvasTarget>(rec_dot).target = feed;

    // --- The monitor --- a post, a dark bezel, and the feed on a panel
    // just in front of it (a Fixed billboard faces the entity's forward).
    ecs::entity const monitor = make_entity(reg, kMonitorPosition, std::nullopt,
        yaw_toward(-glm::vec2{ kMonitorPosition }));
    reg.emplace_component<components3d::Cuboid>(monitor, glm::vec3{ 4.0f, 48.0f, 4.0f }, metal, 0.3f);
    ecs::entity const bezel = make_entity(reg, { 0.0f, 0.0f, 46.0f }, monitor);
    reg.emplace_component<components3d::Cuboid>(bezel, glm::vec3{ 104.0f, 62.0f, 4.0f }, dark, 0.8f);
    ecs::entity const screen = make_entity(reg, { 0.0f, -2.5f, 50.0f }, monitor);
    auto &panel = reg.emplace_component<components3d::Billboard>(screen);
    panel.texture = feed;
    panel.size = { 96.0f, 54.0f };
    panel.facing = components3d::Facing::Fixed;
    ecs::entity const label = make_entity(reg, { 0.0f, 0.0f, 112.0f }, monitor);
    auto &caption = reg.emplace_component<components3d::Text3D>(label);
    caption.content = "SECURITE - CAM 01";
    caption.size = 8.0f;
    caption.facing = components3d::Facing::Fixed;
    caption.color = renderer::Color::from_rgba8(150, 220, 255);

    // --- Over the pyramid --- a sign that turns to face you, and a beam
    // of light marking it from afar.
    ecs::entity const sign = make_entity(reg, { 0.0f, -220.0f, 118.0f });
    auto &sign_text = reg.emplace_component<components3d::Text3D>(sign);
    sign_text.content = "TOUR DE CAISSES\ntirez dedans";
    sign_text.size = 13.0f;
    sign_text.facing = components3d::Facing::Upright;
    sign_text.color = renderer::Color::from_rgba8(255, 220, 150);
    ecs::entity const beam = make_entity(reg, { 0.0f, -220.0f, 96.0f });
    auto &light = reg.emplace_component<components3d::Billboard>(beam);
    light.size = { 5.0f, 400.0f };
    light.tint = renderer::Color(1.0f, 0.85f, 0.4f, 0.35f);
    light.facing = components3d::Facing::Upright;
    // Light, not a solid: no shadow.
    light.cast_shadows = false;

    return Entities{ camera, kills, rec_dot, feed };
}

DiegeticSystem::DiegeticSystem(Entities entities)
    : _entities(entities)
{
}

void DiegeticSystem::execute(float dt, Accessor sys_con, ecs::Command &)
{
    _time += dt;

    // Panning, on the game's clock (it stops on pause), unless the
    // terminal stopped it: then it holds where it was, and picks up from
    // there.
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    if (!controls.is_valid() || controls->camera_pan) {
        _pan_time += dt;
        if (auto &transform = sys_con.get<ecs::Transform>(_entities.camera))
            transform->set_local_rotation(yaw(camera_yaw() + kPanAngle * std::sin(_pan_time * kPanSpeed)));
    }

    // REC blinks once a second.
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (auto &dot = sys_con.get<components2d::Circle>(_entities.rec_dot))
        dot->color = std::fmod(_time, 1.0f) < 0.5f ? renderer::Color::from_rgba8(255, 60, 60) : renderer::Color(0.0f, 0.0f, 0.0f, 0.0f);

    if (auto stats = sys_con.resource<bullethell::Stats>(); stats.is_valid() && stats->kills != _shown_kills) {
        _shown_kills = stats->kills;
        if (auto &text = sys_con.get<components2d::Text>(_entities.kills))
            text->content = "ROBOTS DETRUITS: " + std::to_string(_shown_kills);
    }

    // Enemy markers: only on living robots, only while playing (not over
    // the pause menu).
    bool const playing = flow.is_valid() && flow->phase == bullethell::Phase::Playing;
    for (auto [entity, text] : sys_con.query<components2d::Text>()) {
        if (!sys_con.get<bullethell::Enemy>(entity))
            continue;
        bool const shown = playing && !sys_con.get<bullethell::Dying>(entity);
        text.color = shown ? kMarkerColor : renderer::Color(0.0f, 0.0f, 0.0f, 0.0f);
    }
}

namespace bullethell {

components2d::Text enemy_marker_text()
{
    components2d::Text text;
    text.content = "v";
    text.size = 24.0f;
    text.color = kMarkerColor;
    text.align = components2d::Text::Align::Center;
    return text;
}

components2d::WorldAnchor enemy_marker_anchor()
{
    components2d::WorldAnchor anchor;
    // Over the robot's head (23 units tall), the text's top a bit higher.
    anchor.world_offset = { 0.0f, 0.0f, 26.0f };
    anchor.screen_offset = { 0.0f, -26.0f };
    anchor.max_distance = 900.0f;
    anchor.reference_distance = 250.0f;
    anchor.min_scale = 0.5f;
    anchor.max_scale = 1.3f;
    return anchor;
}

}

// --- The terminal ---

namespace {

constexpr glm::vec3 kTerminalPosition{ -95.0f, -95.0f, 0.0f };
// The canvas, in pixels (16:10).
constexpr float kCanvasWidth = 320.0f;
constexpr float kCanvasHeight = 200.0f;
// Entry i: its text's top at kFirstEntry + i * kEntryStep; its row (what
// the mouse hits, what lights up) kEntryStep tall around it.
constexpr float kFirstEntry = 50.0f;
constexpr float kEntryStep = 32.0f;
constexpr float kEntryTextSize = 20.0f;
// Farther than that from the eye, the terminal can't be used.
constexpr float kReach = 600.0f;
constexpr float kHealCooldown = 15.0f;

renderer::Color const kTerminalGreen = renderer::Color::from_rgba8(120, 255, 160);

float entry_middle(int entry)
{
    return kFirstEntry + static_cast<float>(entry) * kEntryStep + kEntryTextSize * 0.5f;
}

// Which entry's row a canvas pixel row falls in; -1 for none.
int entry_at(float y)
{
    for (int i = 0; i < TerminalSystem::kEntryCount; ++i)
        if (std::abs(y - entry_middle(i)) <= kEntryStep * 0.5f)
            return i;
    return -1;
}

}

TerminalSystem::Entities TerminalSystem::create_entities(ecs::registry &reg)
{
    renderer::AssetId screen{ 0 };
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid())
        screen = store->register_asset<assets::RenderTargetAsset>(std::string("terminal"),
            static_cast<int>(kCanvasWidth), static_cast<int>(kCanvasHeight));
    reg.emplace_resource<bullethell::ArenaControls>();

    auto canvas = [&](ecs::entity e) {
        reg.emplace_component<components2d::CanvasTarget>(e).target = screen;
        return e;
    };
    auto rect = [&](glm::vec2 center, glm::vec2 size, renderer::Color color) {
        ecs::entity const e = canvas(make_entity(reg, { center.x, center.y, 0.0f }));
        reg.emplace_component<components2d::Rect>(e, size, color);
        return e;
    };

    // --- The canvas --- (Rects draw before Texts, in creation order)
    rect({ kCanvasWidth * 0.5f, kCanvasHeight * 0.5f }, { kCanvasWidth, kCanvasHeight },
        renderer::Color::from_rgba8(8, 26, 18));
    rect({ kCanvasWidth * 0.5f, 38.0f }, { kCanvasWidth - 20.0f, 2.0f }, kTerminalGreen);
    ecs::entity const highlight = rect({ kCanvasWidth * 0.5f, entry_middle(0) }, { kCanvasWidth - 20.0f, kEntryStep - 6.0f },
        renderer::Color::from_rgba8(30, 110, 64));
    reg.emplace_component<components2d::Visibility>(highlight).visible = false;
    make_feed_text(reg, screen, { 12.0f, 10.0f }, 20.0f, kTerminalGreen, "TERMINAL ARENE");
    auto entry = [&](int i) {
        return make_feed_text(reg, screen, { 20.0f, kFirstEntry + static_cast<float>(i) * kEntryStep },
            kEntryTextSize, kTerminalGreen, "");
    };
    static_assert(kEntryCount == 4);
    std::array<ecs::entity, kEntryCount> const entries{ entry(0), entry(1), entry(2), entry(3) };
    make_feed_text(reg, screen, { 12.0f, 182.0f }, 10.0f, renderer::Color::from_rgba8(80, 160, 110),
        "clic droit maintenu: utiliser - clic gauche: choisir");

    // --- The stand --- a post, a bezel, the screen just in front of it.
    renderer::Color const metal = renderer::Color::from_rgba8(70, 74, 84);
    ecs::entity const stand = make_entity(reg, kTerminalPosition, std::nullopt,
        yaw_toward(-glm::vec2{ kTerminalPosition }));
    reg.emplace_component<components3d::Cuboid>(stand, glm::vec3{ 4.0f, 30.0f, 4.0f }, metal, 0.3f);
    ecs::entity const bezel = make_entity(reg, { 0.0f, 0.0f, 26.0f }, stand);
    reg.emplace_component<components3d::Cuboid>(bezel, glm::vec3{ 88.0f, 58.0f, 4.0f },
        renderer::Color::from_rgba8(24, 26, 32), 0.8f);
    ecs::entity const panel = make_entity(reg, { 0.0f, -2.5f, 30.0f }, stand);
    auto &billboard = reg.emplace_component<components3d::Billboard>(panel);
    billboard.texture = screen;
    billboard.size = { 80.0f, 50.0f };
    billboard.facing = components3d::Facing::Fixed;
    ecs::entity const label = make_entity(reg, { 0.0f, 0.0f, 90.0f }, stand);
    auto &caption = reg.emplace_component<components3d::Text3D>(label);
    caption.content = "TERMINAL\n(clic droit)";
    caption.size = 7.0f;
    caption.facing = components3d::Facing::Fixed;
    caption.color = kTerminalGreen;

    return Entities{ panel, highlight, entries };
}

TerminalSystem::TerminalSystem(Entities entities, ecs::entity player)
    : _entities(entities), _player(player)
{
}

void TerminalSystem::activate(Accessor &sys_con, int entry)
{
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    if (!controls.is_valid())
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
            if (auto &health = sys_con.get<bullethell::Health>(_player); health && health->current < health->max) {
                health->current += 1;
                _heal_cooldown = kHealCooldown;
            }
            break;
        case 3:
            // EnemySpawnSystem drops robots while it's on.
            controls->auto_spawn = !controls->auto_spawn;
            break;
        default:
            break;
    }
}

void TerminalSystem::execute(float dt, Accessor sys_con, ecs::Command &)
{
    _heal_cooldown = std::max(0.0f, _heal_cooldown - dt);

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
        if (auto &bindings = sys_con.get<input::InputBindings>(_player))
            bindings->enabled = false;
    }
    _using = holding;

    // The entry under the cursor. Edges are tracked here: ButtonInput's
    // just_pressed is already cleared by the time Update runs.
    int hovered = -1;
    auto view = sys_con.resource<renderer::CameraView>();
    auto &billboard = sys_con.get<components3d::Billboard>(_entities.panel);
    auto &global = sys_con.get<ecs::GlobalTransform>(_entities.panel);
    auto occluders = sys_con.resource<renderer::SceneOccluders>();
    if (holding && view.is_valid() && occluders.is_valid() && billboard && global) {
        renderer::CameraView const camera = *view.operator->().operator->();
        // Not through a wall (or a robot) in front of the screen.
        auto hit = renderer::pick_billboard(camera, _cursor, *billboard, *global, *occluders.operator->().operator->());
        if (hit && hit->distance <= kReach)
            hovered = entry_at(hit->uv.y * kCanvasHeight);
    }
    bool const clicking = mouse.is_valid() && mouse->pressed(input::MouseButton::Left);
    if (clicking && !_was_clicking && hovered >= 0)
        activate(sys_con, hovered);
    _was_clicking = clicking;

    if (auto &highlight = sys_con.get<components2d::Visibility>(_entities.highlight))
        highlight->visible = hovered >= 0;
    if (auto &transform = sys_con.get<ecs::Transform>(_entities.highlight); transform && hovered >= 0)
        transform->set_local_position({ kCanvasWidth * 0.5f, entry_middle(hovered), 0.0f });

    // The entries' text, from the current state.
    auto controls = sys_con.resource<bullethell::ArenaControls>();
    bool const night = controls.is_valid() && controls->night;
    bool const pan = !controls.is_valid() || controls->camera_pan;
    bool const dropping = controls.is_valid() && controls->auto_spawn;
    std::string const heal = _heal_cooldown > 0.0f
        ? "SOIN +1 PV   (" + std::to_string(static_cast<int>(std::ceil(_heal_cooldown))) + " s)"
        : "SOIN +1 PV   (pret)";
    std::array<std::string, kEntryCount> const contents{
        std::string("LUMIERE     ") + (night ? "[NUIT]" : "[JOUR]"),
        std::string("CAMERA 01   ") + (pan ? "[PANO]" : "[FIXE]"),
        heal,
        std::string("ROBOTS      ") + (dropping ? "[LARGAGE]" : "[ARRET]"),
    };
    for (int i = 0; i < kEntryCount; ++i)
        if (auto &text = sys_con.get<components2d::Text>(_entities.entries[static_cast<std::size_t>(i)]))
            text->content = contents[static_cast<std::size_t>(i)];
}
