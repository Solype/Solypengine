#include "GameSystem.hpp"
#include "Controls.hpp"
#include "Net.hpp"
#include "WeaponSystem.hpp"
#include <cmath>
#include <cstdio>

namespace {

char const *text_of(tactical::Notice notice)
{
    using enum tactical::Notice;
    switch (notice) {
        case None: return "";
        case HeadShot: return "Tir à la tête";
        case Down: return "Cible neutralisée";
        case Silent: return "Neutralisé en silence";
        case NoCharge: return "Plus de charge";
        case NoWall: return "Approche-toi d'un mur";
        case Armored: return "Cette partie est blindée";
        case TooHard: return "Trop solide";
        case Friend: return "Tir allié !";
    }
    return "";
}

}

void GameSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<WeaponSystem>();
}

void GameSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    using input::KeyCode;
    auto locked = sys.resource<tactical::Level>().operator->();
    tactical::Level& level = *locked.operator->();
    int players = 0;
    int up = 0;
    for (auto [entity, soldier] : sys.query<tactical::Soldier>()) {
        auto& own = sys.get<tactical::Health>(entity);
        ++players;
        up += (own && level.simulates() ? own->left : soldier.state.health) > 0.0f;
    }
    if (level.simulates()) {
        level.lost = level.lost || (players > 0 && up == 0);
        if (!level.won() && !level.lost)
            level.time += dt;
    }
    bool const online = level.mode != net::Mode::Offline;
    auto& health = sys.get<tactical::Health>(level.player);
    bool const down = health && health->left <= 0.0f;

    auto keys = sys.resource<input::ButtonInput<KeyCode>>();
    auto state = sys.resource<ecs::EngineState>();
    if (!keys.is_valid() || !state.is_valid())
        return;

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // The editor's Play: there is no menu to skip.
    state->start_level = false;
#endif
    if (keys->just_pressed(KeyCode::Escape))
        level.paused = !level.paused;
    if (level.paused && keys->just_pressed(KeyCode::Q))
        state->should_stop = true;
    bool const again = keys->just_pressed(KeyCode::B);
    if (again || keys->just_pressed(KeyCode::N)) {
        level.paused = false;
        if (!level.simulates()) {
            // The server decides.
            std::uint8_t const message[] = { tactical::wire::kBuild, again ? std::uint8_t(1) : std::uint8_t(0) };
            if (auto network = sys.resource<net::Network>(); network.is_valid() && (level.won() || level.lost))
                network->send(net::Channel::Reliable, message);
        } else {
        std::uint32_t const seed = again ? level.seed : tactical::random_seed();
        state->between_frames.push_back([seed](ecs::registry& reg) { tactical::build_level(reg, seed); });
        }
    }
    // Ticks go on, of no length. Nobody stops the others' time.
    state->time_scale = level.paused && !online ? 0.0f : 1.0f;
    if (auto& bindings = sys.get<input::InputBindings>(level.player))
        bindings->enabled = !level.paused && !down;
    if (auto window = sys.resource<renderer::WindowInfo>(); window.is_valid())
        window->cursor_mode = level.paused ? renderer::WindowInfo::CursorMode::Visible : renderer::WindowInfo::CursorMode::Locked;

    level.message_left -= dt;

    auto values = sys.resource<ui::Values>();
    auto& weapon = sys.get<tactical::Weapon>(level.player);
    auto& soldier = sys.get<tactical::Soldier>(level.player);
    if (!values.is_valid() || !weapon || !soldier)
        return;
    char text[160];
    std::snprintf(text, sizeof text, "Cibles : %d / %d    Temps : %.1f s    Bâtiment n° %u", level.targets_down, level.targets,
        static_cast<double>(level.time), level.seed);
    std::string objective = text;
    if (online)
        objective += "    Joueurs : " + std::to_string(up) + " / " + std::to_string(players);
    values->set("objective", objective);
    if (weapon->reloading > 0.0f)
        std::snprintf(text, sizeof text, "Recharge...   Charges : %d", weapon->charges);
    else
        std::snprintf(text, sizeof text, "%d / %d   Charges : %d", weapon->ammo, tactical::Weapon::kMagazine, weapon->charges);
    values->set("ammo", text);
    if (health) {
        std::snprintf(text, sizeof text, "Vie : %d", static_cast<int>(std::ceil(health->left)));
        values->set("health", text);
    }
    values->set("help", "ZQSD : bouger   Maj : sprinter   A : marche lente, oui / non   Fn ou Ctrl : s'accroupir   Alt / Espace : se pencher   E : sauter, passer une fenêtre\n"
                        "Clic droit : viser   R : recharger   V : frapper, neutraliser par derrière   F : charge sur un mur de brique\n"
                        "B : recommencer   N : autre bâtiment   Échap : pause");
    if (soldier->notices != level.notices) {
        level.notices = soldier->notices;
        level.message_left = 1.2f;
    }
    values->set("message", level.message_left > 0.0f ? text_of(soldier->notice) : soldier->can_take_down ? "V : neutraliser en silence" : soldier->can_climb ? "E : passer par-dessus" : "");
    {
        using enum tactical::Soldier::Stealth;
        std::string stealth = soldier->stealth == Seen ? "Repéré !" : soldier->stealth == Searched ? "On te cherche" : "Discret";
        auto& transform = sys.get<ecs::Transform>(level.player);
        if (auto const *room = transform ? level.building.room_at(transform->get_local_position()) : nullptr)
            stealth = std::string(tactical::name_of(room->kind)) + "    " + stealth;
        if (auto& bindings = sys.get<input::InputBindings>(level.player); bindings && (bindings->toggled & tactical::controls::kWalk))
            stealth = "Marche lente    " + stealth;
        values->set("stealth", stealth);
    }
    net::NetworkSummary link;
    if (auto network = sys.resource<net::Network>(); network.is_valid())
        link = network->summary();
    if (!level.simulates() && (level.round == 0 || link.state != "connected")) {
        std::snprintf(text, sizeof text, link.state == "disconnected" ? "Pas de réponse du serveur\n%s" : "Connexion au serveur...\n%s",
            link.address.c_str());
    } else if (level.paused) {
        std::snprintf(text, sizeof text, "Pause\nÉchap : reprendre   A : quitter");
    } else if (level.lost) {
        std::snprintf(text, sizeof text, online ? "L'équipe est à terre\nB : recommencer   N : autre bâtiment"
                                                : "Tu es à terre\nB : recommencer   N : autre bâtiment");
    } else if (down && !level.won()) {
        std::snprintf(text, sizeof text, "Tu es à terre\nLes autres continuent");
    } else if (level.won()) {
        std::snprintf(text, sizeof text, "Bâtiment sécurisé en %.1f s\nPrécision : %d %%   N : bâtiment suivant",
            static_cast<double>(level.time), level.shots > 0 ? 100 * level.shots_hit / level.shots : 100);
    } else {
        text[0] = '\0';
    }
    values->set("banner", text);
}
