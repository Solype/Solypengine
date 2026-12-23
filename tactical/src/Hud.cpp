#include "Hud.hpp"
#include "Components.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ui/Components.hpp"
#include <cmath>
#include <string>
#include <type_traits>

namespace {

using renderer::Color;
using Size = ui::Box::Size;

Color const kPanel(0.04f, 0.05f, 0.07f, 0.72f);
Color const kGrey = Color::from_rgba8(172, 178, 190);
Color const kAccent = Color::from_rgba8(255, 172, 40);
Color const kDark = Color::from_rgba8(18, 20, 26);

// Where a box goes in its parent, see ui::Box.
struct Spot {
    glm::vec2 anchor{ 0.0f };
    glm::vec2 pivot{ 0.0f };
    glm::vec2 offset{ 0.0f };
};

struct Hud {
    ecs::registry& reg;
    renderer::AssetId font;
    // The parent of what is given none.
    std::optional<ecs::entity> root = std::nullopt;

    ecs::entity box(ecs::entity const *parent, Spot spot, std::optional<glm::vec2> size = std::nullopt, glm::vec2 padding = {})
    {
        ecs::entity const entity = reg.create_entity();
        auto& global = reg.emplace_component<ecs::GlobalTransform>(entity);
        if (parent)
            global._parent = *parent;
        else
            global._parent = root;
        reg.emplace_component<ecs::Transform>(entity);
        ui::Box box;
        box.anchor = spot.anchor;
        box.pivot = spot.pivot;
        box.offset = spot.offset;
        box.padding = padding;
        if (size) {
            box.width = box.height = Size::Pixels;
            box.size = *size;
        }
        reg.emplace_component<ui::Box>(entity, box);
        return entity;
    }
    // A rectangle of a color, as big as its box.
    ecs::entity panel(ecs::entity const *parent, Spot spot, std::optional<glm::vec2> size, Color color, glm::vec2 padding = {})
    {
        ecs::entity const entity = box(parent, spot, size, padding);
        reg.emplace_component<components2d::Rect>(entity, size.value_or(glm::vec2(0.0f)), color);
        return entity;
    }
    // `label`: with the values in it, see ui::Label.
    ecs::entity text(ecs::entity const *parent, Spot spot, float size, Color color, std::string const& label,
        components2d::Text::Align align = components2d::Text::Align::Left)
    {
        ecs::entity const entity = box(parent, spot);
        components2d::Text text;
        text.font = font;
        text.size = size;
        text.color = color;
        text.align = align;
        reg.emplace_component<components2d::Text>(entity, text);
        reg.emplace_component<ui::Label>(entity, ui::Label{ label });
        return entity;
    }
    ecs::entity stack(ecs::entity const *parent, Spot spot, ui::Stack::Direction direction, ui::Stack::Align align, float spacing)
    {
        ecs::entity const entity = box(parent, spot);
        reg.emplace_component<ui::Stack>(entity, ui::Stack{ direction, align, spacing });
        return entity;
    }
    // Empty, then full as a value says.
    void gauge(ecs::entity const& parent, glm::vec2 at, float width, std::string const& value)
    {
        panel(&parent, { {}, {}, at }, glm::vec2(width, 6.0f), Color(1.0f, 1.0f, 1.0f, 0.14f));
        ecs::entity const full = panel(&parent, { {}, {}, at }, glm::vec2(width, 6.0f), Color::White);
        reg.emplace_component<ui::Bar>(full, ui::Bar{ value, Color::from_rgba8(230, 60, 50), Color::from_rgba8(240, 242, 246) });
    }
    template<typename Tag>
    void tag(ecs::entity entity, Tag value)
    {
        // Until its value is known: the first picture may come before.
        if constexpr (std::is_same_v<Tag, tactical::ShownWhen>)
            reg.get_components<ui::Box>()[entity]->visible = false;
        reg.emplace_component<Tag>(entity, std::move(value));
    }
};

// Their members one by one: a component has a base.
tactical::ShownWhen shown_when(std::string value)
{
    tactical::ShownWhen shown;
    shown.value = std::move(value);
    return shown;
}
tactical::Crosshair crosshair(glm::vec2 side)
{
    tactical::Crosshair bar;
    bar.side = side;
    return bar;
}
tactical::HurtMark hurt_mark(int index)
{
    tactical::HurtMark mark;
    mark.index = index;
    return mark;
}
tactical::HudPip pip(bool team, int index)
{
    tactical::HudPip pip;
    pip.team = team;
    pip.index = index;
    return pip;
}

constexpr glm::vec2 kTop{ 0.5f, 0.0f };
constexpr glm::vec2 kMiddle{ 0.5f, 0.5f };
constexpr auto kCenter = components2d::Text::Align::Center;
constexpr auto kRight = components2d::Text::Align::Right;

}

namespace tactical {

void add_hud(ecs::registry& reg, renderer::AssetId font)
{
    Hud hud{ reg, font };
    using ui::Stack;

    // All of it goes away under a menu.
    {
        ecs::entity const all = hud.box(nullptr, {});
        auto& box = reg.get_components<ui::Box>()[all].value();
        box.width = box.height = Size::Percent;
        hud.tag(all, shown_when("hud"));
        hud.root = all;
    }

    // Red when hit, under the rest.
    {
        ecs::entity const overlay = hud.panel(nullptr, {}, std::nullopt, Color(0.0f, 0.0f, 0.0f, 0.0f));
        auto& box = reg.get_components<ui::Box>()[overlay].value();
        box.width = box.height = Size::Percent;
        box.layer = -1;
        hud.tag(overlay, HurtOverlay{});
    }

    // The top: the clock, the team on its left, the targets still up on its
    // right, how much they know of us under it.
    ecs::entity const clock = hud.panel(nullptr, { kTop, kTop, { 0.0f, 12.0f } }, glm::vec2(104.0f, 42.0f), kPanel);
    hud.text(&clock, { kMiddle, kMiddle }, 28.0f, Color::White, "{clock}", kCenter);
    ecs::entity const stealth = hud.panel(nullptr, { kTop, kTop, { 0.0f, 60.0f } }, std::nullopt, kPanel, { 10.0f, 3.0f });
    hud.text(&stealth, { kMiddle, kMiddle }, 13.0f, Color::White, "{stealth}", kCenter);
    hud.tag(stealth, StealthPill{});
    for (int i = 0; i < HudPip::kTeam; ++i)
        hud.tag(hud.panel(nullptr, { kTop, { 1.0f, 0.0f }, { -62.0f - static_cast<float>(i) * 16.0f, 20.0f } }, glm::vec2(12.0f, 26.0f), kPanel),
            pip(true, i));
    for (int i = 0; i < HudPip::kTargets; ++i)
        hud.tag(hud.panel(nullptr, { kTop, {}, { 62.0f + static_cast<float>(i) * 11.0f, 22.0f } }, glm::vec2(8.0f, 22.0f), kPanel),
            pip(false, i));

    // Top left: what to do.
    ecs::entity const objective = hud.panel(nullptr, { {}, {}, { 20.0f, 16.0f } }, std::nullopt, kPanel, { 12.0f, 8.0f });
    reg.emplace_component<ui::Stack>(objective, ui::Stack{ Stack::Direction::Column, Stack::Align::Start, 3.0f });
    hud.text(&objective, {}, 12.0f, kAccent, "OBJECTIF   •   {building}");
    hud.text(&objective, {}, 17.0f, Color::White, "{objective}");
    hud.text(&objective, {}, 12.0f, kGrey, "{hint}");

    // Top right: who was brought down, by whom.
    ecs::entity const feed = hud.stack(nullptr, { { 1.0f, 0.0f }, { 1.0f, 0.0f }, { -20.0f, 16.0f } }, Stack::Direction::Column, Stack::Align::End, 4.0f);
    for (int i = 0; i < 3; ++i) {
        std::string const value = "feed" + std::to_string(i);
        ecs::entity const line = hud.panel(&feed, {}, std::nullopt, kPanel, { 10.0f, 4.0f });
        reg.get_components<ui::Box>()[line]->order = i;
        hud.text(&line, {}, 15.0f, Color::White, "{" + value + "}");
        hud.tag(line, shown_when(value));
    }

    // Bottom left: health, and where we are.
    glm::vec2 const bottom_left{ 0.0f, 1.0f };
    hud.text(nullptr, { bottom_left, bottom_left, { 22.0f, -98.0f } }, 13.0f, kGrey, "{room}");
    ecs::entity const health = hud.panel(nullptr, { bottom_left, bottom_left, { 20.0f, -20.0f } }, glm::vec2(250.0f, 70.0f), kPanel);
    hud.text(&health, { { 0.0f, 0.5f }, { 0.0f, 0.5f }, { 16.0f, 0.0f } }, 42.0f, Color::White, "{health}");
    hud.text(&health, { {}, {}, { 100.0f, 16.0f } }, 12.0f, kGrey, "VIE");
    hud.gauge(health, { 100.0f, 38.0f }, 134.0f, "health_ratio");

    // Bottom right: the rifle, and the charges beside.
    glm::vec2 const bottom_right{ 1.0f, 1.0f };
    ecs::entity const ammo = hud.panel(nullptr, { bottom_right, bottom_right, { -20.0f, -20.0f } }, glm::vec2(250.0f, 70.0f), kPanel);
    hud.text(&ammo, { { 1.0f, 0.5f }, { 1.0f, 0.5f }, { -56.0f, 0.0f } }, 42.0f, Color::White, "{ammo}", kRight);
    hud.text(&ammo, { { 1.0f, 0.5f }, { 1.0f, 0.5f }, { -14.0f, 4.0f } }, 17.0f, kGrey, "{magazine}", kRight);
    hud.text(&ammo, { {}, {}, { 16.0f, 16.0f } }, 12.0f, kGrey, "{weapon}");
    hud.gauge(ammo, { 16.0f, 38.0f }, 120.0f, "ammo_ratio");
    ecs::entity const gadget = hud.panel(nullptr, { bottom_right, bottom_right, { -280.0f, -20.0f } }, glm::vec2(70.0f, 70.0f), kPanel);
    ecs::entity const key = hud.panel(&gadget, { {}, {}, { 6.0f, 6.0f } }, glm::vec2(18.0f, 18.0f), kAccent);
    hud.text(&key, { kMiddle, kMiddle }, 13.0f, kDark, "F", kCenter);
    hud.text(&gadget, { kMiddle, kMiddle, { 4.0f, 2.0f } }, 24.0f, Color::White, "×{charges}", kCenter);
    hud.text(&gadget, { { 0.5f, 1.0f }, { 0.5f, 1.0f }, { 0.0f, -5.0f } }, 10.0f, kGrey, "CHARGE", kCenter);

    // The middle: crosshair, hits, where it hurts from, what can be done.
    for (glm::vec2 const side : { glm::vec2(-1, 0), glm::vec2(1, 0), glm::vec2(0, -1), glm::vec2(0, 1) })
        hud.tag(hud.panel(nullptr, { kMiddle, kMiddle }, glm::abs(side) * 6.0f + 2.0f, Color::White), crosshair(side));
    hud.tag(hud.panel(nullptr, { kMiddle, kMiddle }, glm::vec2(2.0f), Color::White), Crosshair{});
    hud.tag(hud.text(nullptr, { kMiddle, kMiddle, { 0.0f, -2.0f } }, 40.0f, Color::White, "×", kCenter), HitMarker{});
    for (int i = 0; i < HurtMark::kDots; ++i)
        hud.tag(hud.panel(nullptr, { kMiddle, kMiddle }, glm::vec2(i == HurtMark::kDots / 2 ? 12.0f : 9.0f), Color::from_rgba8(230, 40, 30)), hurt_mark(i));

    hud.text(nullptr, { kMiddle, { 0.5f, 0.0f }, { 0.0f, 130.0f } }, 18.0f, kAccent, "{message}", kCenter);
    ecs::entity const prompt = hud.panel(nullptr, { kMiddle, { 0.5f, 0.0f }, { 0.0f, 84.0f } }, std::nullopt, kPanel, { 8.0f, 6.0f });
    reg.emplace_component<ui::Stack>(prompt, ui::Stack{ Stack::Direction::Row, Stack::Align::Center, 10.0f });
    ecs::entity const prompt_key = hud.panel(&prompt, {}, std::nullopt, kAccent, { 7.0f, 2.0f });
    hud.text(&prompt_key, {}, 15.0f, kDark, "{prompt_key}");
    hud.text(&prompt, {}, 16.0f, Color::White, "{prompt}");
    hud.tag(prompt, shown_when("prompt"));

    // The sight's, when aiming: a dot, a ring around it, four marks.
    Color const red = Color::from_rgba8(255, 50, 36);
    constexpr float kRing = 22.0f;
    constexpr int kSteps = 48;
    hud.tag(hud.panel(nullptr, { kMiddle, kMiddle }, glm::vec2(4.0f), red), Reticle{});
    for (int i = 0; i < kSteps; ++i) {
        float const angle = glm::radians(360.0f) * static_cast<float>(i) / static_cast<float>(kSteps);
        hud.tag(hud.panel(nullptr, { kMiddle, kMiddle, glm::vec2(std::cos(angle), std::sin(angle)) * kRing }, glm::vec2(2.0f), red), Reticle{});
    }
    for (glm::vec2 const side : { glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1) })
        hud.tag(hud.panel(nullptr, { kMiddle, kMiddle, side * (kRing + 4.0f) }, glm::abs(side) * 6.0f + 2.0f, red), Reticle{});

    // Over everything: the end.
    ecs::entity const banner = hud.panel(nullptr, { { 0.5f, 0.38f }, kMiddle }, std::nullopt, Color(0.03f, 0.04f, 0.06f, 0.85f), { 30.0f, 18.0f });
    reg.get_components<ui::Box>()[banner]->layer = 10;
    reg.emplace_component<ui::Stack>(banner, ui::Stack{ Stack::Direction::Column, Stack::Align::Center, 10.0f });
    hud.text(&banner, {}, 30.0f, Color::White, "{banner}", kCenter);
    hud.text(&banner, {}, 15.0f, kGrey, "{banner_more}", kCenter);
    hud.tag(banner, shown_when("banner"));
}

void add_menus(ecs::registry& reg, renderer::AssetId font)
{
    Hud hud{ reg, font };
    constexpr float kWidth = 380.0f;

    // The whole window, a title, a column to fill.
    auto const screen = [&](std::string const& shown, std::string const& title, bool help) {
        ecs::entity const all = hud.panel(nullptr, {}, std::nullopt, Color(0.02f, 0.03f, 0.05f, 0.72f));
        auto& box = reg.get_components<ui::Box>()[all].value();
        box.width = box.height = Size::Percent;
        box.layer = 100;
        hud.tag(all, shown_when(shown));
        hud.text(&all, { { 0.5f, 0.09f }, kTop }, 46.0f, Color::White, title, kCenter);
        hud.text(&all, { { 0.5f, 0.18f }, kTop }, 16.0f, kAccent, "{status}", kCenter);
        if (help)
            hud.text(&all, { { 0.5f, 1.0f }, { 0.5f, 1.0f }, { 0.0f, -18.0f } }, 14.0f, kGrey,
                "ZQSD : bouger   Maj : sprinter   A : marche lente, oui / non   Fn ou Ctrl : s'accroupir\n"
                "Alt / Espace : se pencher (maintenir)   F3 : hitbox\n"
                "E : sauter, passer une fenêtre   R : recharger   1 / 2 : changer d'arme   Clic droit : viser\n"
                "V : frapper, neutraliser par derrière   F : charge sur un mur de brique ou renforcé\n"
                "B : recommencer   N : autre bâtiment", kCenter);
        return hud.stack(&all, { kMiddle, kMiddle }, ui::Stack::Direction::Column, ui::Stack::Align::Center, 8.0f);
    };
    int order = 0;
    // `shown`: only while that value isn't empty.
    auto const button = [&](ecs::entity const& column, std::string const& action, std::string const& label, char const *shown = nullptr) {
        ecs::entity const entity = hud.panel(&column, {}, glm::vec2(kWidth, 44.0f), kPanel);
        reg.get_components<ui::Box>()[entity]->order = order++;
        ui::Button button;
        button.action = action;
        reg.emplace_component<ui::Button>(entity, button);
        hud.text(&entity, { kMiddle, kMiddle }, 19.0f, Color::White, label, kCenter);
        if (shown)
            hud.tag(entity, shown_when(shown));
    };
    auto const line = [&](ecs::entity const& column, std::string const& label, char const *shown = nullptr) {
        ecs::entity const entity = hud.text(&column, {}, 16.0f, kGrey, label, kCenter);
        reg.get_components<ui::Box>()[entity]->order = order++;
        if (shown)
            hud.tag(entity, shown_when(shown));
    };

    ecs::entity const main = screen("menu_main", "TACTICAL", true);
    button(main, "play", "Jouer seul");
    button(main, "host", "Héberger une partie");
    button(main, "join", "Rejoindre une partie");
    button(main, "style", "Personnaliser");
    button(main, "robots", "Robots : {robots}");
    button(main, "hitboxes", "Hitbox visibles : {hitboxes}");
    button(main, "quit", "Quitter");

    ecs::entity const join = screen("menu_join", "REJOINDRE", false);
    line(join, "Adresse de l'hôte, par exemple 192.168.1.10");
    {
        ecs::entity const frame = hud.panel(&join, {}, glm::vec2(kWidth, 48.0f), Color(0.0f, 0.0f, 0.0f, 0.6f));
        reg.get_components<ui::Box>()[frame]->order = order++;
        ecs::entity const typed = hud.box(&frame, { kMiddle, kMiddle });
        components2d::Text text;
        text.font = font;
        text.size = 22.0f;
        text.align = kCenter;
        reg.emplace_component<components2d::Text>(typed, text);
        ui::Field field;
        field.value = "address";
        field.action = "connect";
        reg.emplace_component<ui::Field>(typed, field);
    }
    button(join, "connect", "Se connecter");
    button(join, "back", "Retour");

    // On the left: the player stands on the right (AppearanceSystem).
    ecs::entity const all = hud.box(nullptr, {});
    auto& style_box = reg.get_components<ui::Box>()[all].value();
    style_box.width = style_box.height = Size::Percent;
    style_box.layer = 100;
    hud.tag(all, shown_when("menu_style"));
    ecs::entity const shade = hud.panel(&all, { { 0.25f, 0.0f }, kTop }, std::nullopt, Color(0.02f, 0.03f, 0.05f, 0.72f));
    auto& shade_box = reg.get_components<ui::Box>()[shade].value();
    shade_box.width = shade_box.height = Size::Percent;
    shade_box.size = { 36.0f, 100.0f };
    hud.text(&all, { { 0.25f, 0.07f }, kTop }, 46.0f, Color::White, "PERSONNALISER", kCenter);
    ecs::entity const look = hud.stack(&all, { { 0.25f, 0.55f }, kMiddle }, ui::Stack::Direction::Column, ui::Stack::Align::Center, 8.0f);
    button(look, "primary", "1 : {primary}");
    line(look, "{primary_about}");
    button(look, "secondary", "2 : {secondary}");
    line(look, "{secondary_about}");
    button(look, "kit", "Équipement : {kit}");
    line(look, "{kit_about}");
    button(look, "outfit", "Tenue : {outfit}");
    button(look, "skin", "Peau : {skin}");
    button(look, "weapon", "Couleur des armes : {weapon_color}");
    button(look, "back", "Retour");

    ecs::entity const pause = screen("menu_pause", "PAUSE", true);
    line(pause, "Adresse à donner aux autres : {lan}", "lan");
    button(pause, "resume", "Reprendre");
    button(pause, "again", "Recommencer", "own_game");
    button(pause, "next", "Autre bâtiment", "own_game");
    button(pause, "robots", "Robots : {robots}", "own_game");
    button(pause, "hitboxes", "Hitbox visibles : {hitboxes}");
    button(pause, "leave", "Menu principal");
    button(pause, "quit", "Quitter le jeu");
}

}
