#include "HudSystem.hpp"
#include "PlayerControlSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include <algorithm>
#include <cstdio>
#include <string>

namespace {

renderer::Color const kDim = renderer::Color::from_rgba8(170, 170, 170);
renderer::Color const kHighlight = renderer::Color::from_rgba8(255, 210, 60);

}

void HudSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<PlayerControlSystem>();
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
    auto world = sys_con.resource<bullethell::World>();
    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!world.is_valid() || !flow.is_valid() || !stats.is_valid())
        return;
    bullethell::HudEntities const hud = world->hud;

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
    for (ecs::entity e : { hud.stats, hud.health_label, hud.health_back, hud.controls })
        set_visible(sys_con, e, playing);

    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "Temps : %.1f s    Kills : %d", stats->survived_time, stats->kills);
    set_text(sys_con, hud.stats, buffer);

    auto &health = sys_con.get<bullethell::Health>(world->player);
    float const ratio = health && health->max > 0
        ? std::clamp(static_cast<float>(health->current) / static_cast<float>(health->max), 0.0f, 1.0f)
        : 0.0f;
    set_visible(sys_con, hud.health_fill, playing && ratio > 0.0f);
    if (auto &fill = sys_con.get<components2d::Rect>(hud.health_fill)) {
        float const width = bullethell::kHealthBarWidth * ratio;
        fill->size.x = width;
        // Green when healthy, red when nearly dead.
        fill->color = renderer::Color(1.0f - ratio, ratio, 0.15f);
        // Rects are centered: keep the left edge anchored as it shrinks.
        if (auto &transform = sys_con.get<ecs::Transform>(hud.health_fill))
            transform->set_local_position({ bullethell::kHealthBarLeft + width * 0.5f, bullethell::kHealthBarTop + bullethell::kHealthBarHeight * 0.5f, 0.0f });
    }

    // --- Menu / pause / game over / join screens ---
    bool const screen = !playing || connecting;
    for (ecs::entity e : { hud.backdrop, hud.title, hud.subtitle, hud.hint })
        set_visible(sys_con, e, screen);

    switch (phase) {
        case bullethell::Phase::Menu:
            set_text(sys_con, hud.title, "BULLET HELL 3D");
            // A level that couldn't be opened, above all.
            if (auto scenes = sys_con.resource<scenes::Scenes>(); scenes.is_valid() && !scenes->error().empty())
                status = "Impossible d'ouvrir " + scenes->error();
            set_text(sys_con, hud.subtitle, status.empty() ? "Une démo Solypengine" : status.c_str());
            break;
        case bullethell::Phase::Join: {
            set_text(sys_con, hud.title, "REJOINDRE");
            std::string const field = "Adresse du serveur : " + flow->address + "_";
            set_text(sys_con, hud.subtitle, field.c_str());
            break;
        }
        case bullethell::Phase::Paused:
            set_text(sys_con, hud.title, "PAUSE");
            std::snprintf(buffer, sizeof(buffer), "Temps : %.1f s    Kills : %d", stats->survived_time, stats->kills);
            set_text(sys_con, hud.subtitle, buffer);
            break;
        case bullethell::Phase::GameOver:
            set_text(sys_con, hud.title, "GAME OVER");
            std::snprintf(buffer, sizeof(buffer), "Survécu %.1f s    -    %d kills", stats->survived_time, stats->kills);
            set_text(sys_con, hud.subtitle, buffer);
            break;
        case bullethell::Phase::Playing:
            if (connecting) {
                set_text(sys_con, hud.title, "CONNEXION...");
                std::string const line = "au serveur " + server;
                set_text(sys_con, hud.subtitle, line.c_str());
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
    set_text(sys_con, hud.hint, hint);

    auto const entries = bullethell::menu_entries(phase, online);
    for (std::size_t i = 0; i < hud.entries.size(); ++i) {
        ecs::entity const e = hud.entries[i];
        bool const shown = screen && i < entries.size();
        set_visible(sys_con, e, shown);
        if (!shown)
            continue;

        bool const is_selected = static_cast<int>(i) == selected;
        std::string label = entries[i].label;
        if (entries[i].action == bullethell::MenuAction::Level)
            label += flow->level;
        if (is_selected)
            label = ">  " + label + "  <";
        set_text(sys_con, e, label.c_str());
        if (auto &text = sys_con.get<components2d::Text>(e))
            text->color = is_selected ? kHighlight : kDim;
    }
}
