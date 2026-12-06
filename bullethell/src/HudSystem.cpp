#include "HudSystem.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include <algorithm>
#include <cstdio>
#include <string>

namespace {

constexpr float kHealthBarLeft = 60.0f;
constexpr float kHealthBarTop = 54.0f;
constexpr float kHealthBarWidth = 200.0f;
constexpr float kHealthBarHeight = 18.0f;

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
renderer::Color const kHighlight = renderer::Color::from_rgba8(255, 210, 60);

}

HudSystem::Entities HudSystem::create_entities(ecs::registry &reg, float screen_width, float screen_height)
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
        return make_text(reg, center_x, bullethell::menu_entry_top(static_cast<std::size_t>(index), screen_height), bullethell::kMenuEntryHeight, Align::Center, kDim);
    };
    std::array<ecs::entity, bullethell::kMaxMenuEntries> const entries{ make_entry(0), make_entry(1), make_entry(2), make_entry(3) };
    ecs::entity const hint = make_text(reg, center_x, screen_height - 70.0f, 20.0f, Align::Center, kDim);

    reg.get_components<components2d::Text>()[health_label]->content = "PV";
    reg.get_components<components2d::Text>()[controls]->content =
        "ZQSD : bouger    Souris : viser    Clic gauche : tirer    Échap : pause    F3 : debug";

    return Entities{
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

HudSystem::HudSystem(ecs::entity player, Entities entities)
    : _player(player), _entities(entities)
{
}

void HudSystem::set_visible(Accessor &sys_con, ecs::entity entity, bool visible)
{
    if (auto &vis = sys_con.get<components2d::Visibility>(entity))
        vis->visible = visible;
}

void HudSystem::set_text(Accessor &sys_con, ecs::entity entity, char const *content)
{
    if (auto &text = sys_con.get<components2d::Text>(entity); text && text->content != content)
        text->content = content;
}

void HudSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!flow.is_valid() || !stats.is_valid())
        return;

    bullethell::Phase const phase = flow->phase;
    int const selected = flow->selected;
    bool const online = flow->online;
    bool const playing = phase == bullethell::Phase::Playing;

    // A client still reaching its server: a screen saying so, over the
    // empty arena.
    std::string status;
    bool connecting = false;
    std::string server;
    if (auto network = sys_con.resource<net::Network>(); network.is_valid()) {
        status = network->status();
        net::NetworkSummary const summary = network->summary();
        connecting = summary.mode == net::Mode::Client && summary.state != "connected";
        server = summary.address;
    }

    // --- In-game HUD ---
    for (ecs::entity e : { _entities.stats, _entities.health_label, _entities.health_back, _entities.controls })
        set_visible(sys_con, e, playing);

    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "Temps : %.1f s    Kills : %d", stats->survived_time, stats->kills);
    set_text(sys_con, _entities.stats, buffer);

    auto &health = sys_con.get<bullethell::Health>(_player);
    float const ratio = health && health->max > 0
        ? std::clamp(static_cast<float>(health->current) / static_cast<float>(health->max), 0.0f, 1.0f)
        : 0.0f;
    set_visible(sys_con, _entities.health_fill, playing && ratio > 0.0f);
    if (auto &fill = sys_con.get<components2d::Rect>(_entities.health_fill)) {
        float const width = kHealthBarWidth * ratio;
        fill->size.x = width;
        // Green when healthy, red when nearly dead.
        fill->color = renderer::Color(1.0f - ratio, ratio, 0.15f);
        // Rects are centered: keep the left edge anchored as it shrinks.
        if (auto &transform = sys_con.get<ecs::Transform>(_entities.health_fill))
            transform->set_local_position({ kHealthBarLeft + width * 0.5f, kHealthBarTop + kHealthBarHeight * 0.5f, 0.0f });
    }

    // --- Menu / pause / game over / join screens ---
    bool const screen = !playing || connecting;
    for (ecs::entity e : { _entities.backdrop, _entities.title, _entities.subtitle, _entities.hint })
        set_visible(sys_con, e, screen);

    switch (phase) {
        case bullethell::Phase::Menu:
            set_text(sys_con, _entities.title, "BULLET HELL 3D");
            set_text(sys_con, _entities.subtitle, status.empty() ? "Une démo Solypengine" : status.c_str());
            break;
        case bullethell::Phase::Join: {
            set_text(sys_con, _entities.title, "REJOINDRE");
            std::string const field = "Adresse du serveur : " + flow->address + "_";
            set_text(sys_con, _entities.subtitle, field.c_str());
            break;
        }
        case bullethell::Phase::Paused:
            set_text(sys_con, _entities.title, "PAUSE");
            std::snprintf(buffer, sizeof(buffer), "Temps : %.1f s    Kills : %d", stats->survived_time, stats->kills);
            set_text(sys_con, _entities.subtitle, buffer);
            break;
        case bullethell::Phase::GameOver:
            set_text(sys_con, _entities.title, "GAME OVER");
            std::snprintf(buffer, sizeof(buffer), "Survécu %.1f s    -    %d kills", stats->survived_time, stats->kills);
            set_text(sys_con, _entities.subtitle, buffer);
            break;
        case bullethell::Phase::Playing:
            if (connecting) {
                set_text(sys_con, _entities.title, "CONNEXION...");
                std::string const line = "au serveur " + server;
                set_text(sys_con, _entities.subtitle, line.c_str());
            }
            break;
    }

    char const* hint = "Souris ou Z/S : choisir    Clic ou Entrée : valider";
    if (phase == bullethell::Phase::Paused)
        hint = "Souris ou Z/S : choisir    Clic ou Entrée : valider    Échap : reprendre";
    else if (phase == bullethell::Phase::Join)
        hint = "Tapez l'adresse (ex. 192.168.1.20 ou 192.168.1.20:27015)    Entrée : valider    Échap : retour";
    else if (connecting)
        hint = "Échap : menu (Quitter la partie pour abandonner)";
    set_text(sys_con, _entities.hint, hint);

    auto const entries = bullethell::menu_entries(phase, online);
    for (std::size_t i = 0; i < _entities.entries.size(); ++i) {
        ecs::entity const e = _entities.entries[i];
        bool const shown = screen && i < entries.size();
        set_visible(sys_con, e, shown);
        if (!shown)
            continue;

        bool const is_selected = static_cast<int>(i) == selected;
        std::snprintf(buffer, sizeof(buffer), is_selected ? ">  %s  <" : "%s", entries[i].label);
        set_text(sys_con, e, buffer);
        if (auto &text = sys_con.get<components2d::Text>(e))
            text->color = is_selected ? kHighlight : kDim;
    }
}
