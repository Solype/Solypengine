#include "Diegetic.hpp"
#include "WorldScreens.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <cmath>
#include <string>
#include <utility>

namespace bullethell {

namespace {

// The security camera: high on a pole left of the start, looking over it
// toward the pyramid.
constexpr glm::vec3 kCameraPosition{ -150.0f, 120.0f, 90.0f };

// The monitor showing its feed: right of the start, turned toward it.
constexpr glm::vec3 kMonitorPosition{ 95.0f, -95.0f, 0.0f };

// The feed's size, in pixels: 16:9.
constexpr int kFeedWidth = 320;
constexpr int kFeedHeight = 180;

renderer::Color const kMarkerColor = renderer::Color::from_rgba8(255, 90, 60);

}

float yaw_toward(glm::vec2 d)
{
    return glm::degrees(std::atan2(d.x, -d.y));
}

glm::quat yaw(float degrees)
{
    return glm::angleAxis(glm::radians(degrees), glm::vec3{ 0.0f, 0.0f, 1.0f });
}

float security_camera_yaw()
{
    return yaw_toward(glm::vec2{ 0.0f, -150.0f } - glm::vec2{ kCameraPosition });
}

ecs::entity make_entity(ecs::registry &reg, glm::vec3 position, std::optional<ecs::entity> parent, float yaw_degrees)
{
    ecs::entity e = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(e)._parent = parent;
    auto &transform = reg.emplace_component<ecs::Transform>(e);
    transform.set_local_position(position);
    transform.set_local_rotation(yaw(yaw_degrees));
    return e;
}

ecs::entity make_screen_text(ecs::registry &reg, renderer::AssetId screen, glm::vec2 at, float size,
    renderer::Color color, std::string content)
{
    ecs::entity e = make_entity(reg, { at.x, at.y, 0.0f });
    auto &text = reg.emplace_component<components2d::Text>(e);
    text.content = std::move(content);
    text.size = size;
    text.color = color;
    reg.emplace_component<components2d::CanvasTarget>(e).target = screen;
    return e;
}

DiegeticEntities create_diegetic(ecs::registry &reg)
{
    renderer::AssetId feed{ 0 };
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid())
        feed = store->register_asset<assets::RenderTargetAsset>(std::string("security-camera"), kFeedWidth, kFeedHeight);

    renderer::Color const metal = renderer::Color::from_rgba8(70, 74, 84);
    renderer::Color const dark = renderer::Color::from_rgba8(24, 26, 32);

    // --- The security camera --- first-person (distance 0): it sees from
    // its own position, the way it faces.
    ecs::entity const camera = make_entity(reg, kCameraPosition, std::nullopt, security_camera_yaw());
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
    make_screen_text(reg, feed, { 10.0f, 10.0f }, 20.0f, renderer::Color::White, "CAM 01");
    make_screen_text(reg, feed, { 244.0f, 10.0f }, 20.0f, renderer::Color::from_rgba8(255, 60, 60), "REC");
    ecs::entity const kills = make_screen_text(reg, feed, { 10.0f, 150.0f }, 20.0f,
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

    return DiegeticEntities{ camera, kills, rec_dot, feed };
}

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
