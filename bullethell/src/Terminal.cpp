#include "Terminal.hpp"
#include "Diegetic.hpp"
#include "WorldScreens.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <string>

namespace bullethell {

namespace {

constexpr glm::vec3 kTerminalPosition{ -95.0f, -95.0f, 0.0f };

renderer::Color const kTerminalGreen = renderer::Color::from_rgba8(120, 255, 160);

}

TerminalEntities create_terminal(ecs::registry &reg)
{
    renderer::AssetId screen{ 0 };
    if (auto store = reg.resource<assets::AssetStore>(); store.is_valid())
        screen = store->register_asset<assets::RenderTargetAsset>(std::string("terminal"),
            static_cast<int>(kTerminalWidth), static_cast<int>(kTerminalHeight));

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
    rect({ kTerminalWidth * 0.5f, kTerminalHeight * 0.5f }, { kTerminalWidth, kTerminalHeight },
        renderer::Color::from_rgba8(8, 26, 18));
    rect({ kTerminalWidth * 0.5f, 38.0f }, { kTerminalWidth - 20.0f, 2.0f }, kTerminalGreen);
    ecs::entity const highlight = rect({ kTerminalWidth * 0.5f, terminal_entry_middle(0) }, { kTerminalWidth - 20.0f, kTerminalEntryStep - 6.0f },
        renderer::Color::from_rgba8(30, 110, 64));
    reg.emplace_component<components2d::Visibility>(highlight).visible = false;
    make_screen_text(reg, screen, { 12.0f, 10.0f }, 20.0f, kTerminalGreen, "TERMINAL ARENE");
    auto entry = [&](int i) {
        return make_screen_text(reg, screen, { 20.0f, kTerminalFirstEntry + static_cast<float>(i) * kTerminalEntryStep },
            kTerminalTextSize, kTerminalGreen, "");
    };
    static_assert(kTerminalEntries == 5);
    std::array<ecs::entity, kTerminalEntries> const entries{ entry(0), entry(1), entry(2), entry(3), entry(4) };
    make_screen_text(reg, screen, { 12.0f, 182.0f }, 10.0f, renderer::Color::from_rgba8(80, 160, 110),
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

    return TerminalEntities{ panel, highlight, entries };
}

}
