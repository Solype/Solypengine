#include "Hud.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "graphics/Color.hpp"

namespace bullethell {

namespace {

ecs::entity make_text(ecs::registry &reg, float x, float y, float size,
    components2d::Text::Align align, renderer::Color color)
{
    ecs::entity e = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(e);
    reg.emplace_component<ecs::Transform>(e).set_local_position({ x, y, 0.0f });
    auto &text = reg.emplace_component<components2d::Text>(e);
    text.size = size;
    text.align = align;
    text.color = color;
    reg.emplace_component<components2d::Visibility>(e).visible = false;
    return e;
}

// Rects are drawn centered on their position.
ecs::entity make_rect(ecs::registry &reg, float center_x, float center_y, float width, float height, renderer::Color color)
{
    ecs::entity e = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(e);
    reg.emplace_component<ecs::Transform>(e).set_local_position({ center_x, center_y, 0.0f });
    reg.emplace_component<components2d::Rect>(e, glm::vec2{ width, height }, color);
    reg.emplace_component<components2d::Visibility>(e).visible = false;
    return e;
}

renderer::Color const kWhite = renderer::Color::White;
renderer::Color const kDim = renderer::Color::from_rgba8(170, 170, 170);

}

HudEntities create_hud(ecs::registry &reg, float screen_width, float screen_height)
{
    using Align = components2d::Text::Align;
    float const center_x = screen_width * 0.5f;

    // Order matters within a kind: Rects draw in creation order, so the
    // full-screen backdrop is created before anything meant to sit on it.
    // (Text always draws after every Rect.)
    ecs::entity const backdrop = make_rect(reg, center_x, screen_height * 0.5f, screen_width, screen_height,
        renderer::Color(0.0f, 0.0f, 0.0f, 0.65f));
    ecs::entity const health_back = make_rect(reg, kHealthBarLeft + kHealthBarWidth * 0.5f, kHealthBarTop + kHealthBarHeight * 0.5f,
        kHealthBarWidth, kHealthBarHeight, renderer::Color::from_rgba8(50, 50, 50));
    ecs::entity const health_fill = make_rect(reg, kHealthBarLeft + kHealthBarWidth * 0.5f, kHealthBarTop + kHealthBarHeight * 0.5f,
        kHealthBarWidth, kHealthBarHeight, renderer::Color::Green);

    ecs::entity const stats = make_text(reg, 20.0f, 20.0f, 22.0f, Align::Left, kWhite);
    ecs::entity const health_label = make_text(reg, 20.0f, kHealthBarTop, 20.0f, Align::Left, kWhite);
    ecs::entity const controls = make_text(reg, 20.0f, screen_height - 36.0f, 18.0f, Align::Left, kDim);

    ecs::entity const title = make_text(reg, center_x, screen_height * 0.2f, 72.0f, Align::Center, kWhite);
    ecs::entity const subtitle = make_text(reg, center_x, screen_height * 0.2f + 90.0f, 26.0f, Align::Center, kDim);
    // Below the middle of the screen: the player sits there, and it's
    // still visible (dimmed) behind the menus.
    auto make_entry = [&](int index) {
        return make_text(reg, center_x, menu_entry_top(static_cast<std::size_t>(index), screen_height), kMenuEntryHeight, Align::Center, kDim);
    };
    std::array<ecs::entity, kMaxMenuEntries> const entries{ make_entry(0), make_entry(1), make_entry(2), make_entry(3), make_entry(4) };
    ecs::entity const hint = make_text(reg, center_x, screen_height - 70.0f, 20.0f, Align::Center, kDim);

    reg.get_components<components2d::Text>()[health_label]->content = "PV";
    reg.get_components<components2d::Text>()[controls]->content =
        "ZQSD : bouger    Souris : viser    Clic gauche : tirer    Échap : pause    F3 : debug";

    return HudEntities{
        .stats = stats,
        .health_label = health_label,
        .health_back = health_back,
        .health_fill = health_fill,
        .controls = controls,
        .backdrop = backdrop,
        .title = title,
        .subtitle = subtitle,
        .entries = entries,
        .hint = hint,
    };
}

ecs::entity create_debug_text(ecs::registry &reg, float screen_width)
{
    ecs::entity e = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(e);
    reg.emplace_component<ecs::Transform>(e).set_local_position({ screen_width - 20.0f, 20.0f, 0.0f });
    auto &text = reg.emplace_component<components2d::Text>(e);
    text.size = 18.0f;
    text.align = components2d::Text::Align::Right;
    text.color = renderer::Color::from_rgba8(120, 255, 140);
    reg.emplace_component<components2d::Visibility>(e).visible = false;
    return e;
}

}
