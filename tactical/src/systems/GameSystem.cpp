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

bool brings_down(tactical::Notice notice)
{
    using enum tactical::Notice;
    return notice == HeadShot || notice == Down || notice == Silent;
}

constexpr float kFeedTime = 6.0f;

void tell(tactical::HudState& hud, std::string line)
{
    for (std::size_t i = hud.feed.size() - 1; i > 0; --i) {
        hud.feed[i] = hud.feed[i - 1];
        hud.feed_left[i] = hud.feed_left[i - 1];
    }
    hud.feed[0] = std::move(line);
    hud.feed_left[0] = kFeedTime;
}

// What happened since, for the HUD: hits, robots down, a wound.
void follow(tactical::Level& level, tactical::Soldier const& soldier, tactical::Health const *health, bool told, float dt)
{
    tactical::HudState& hud = level.hud;
    hud.marker = std::max(hud.marker - dt, 0.0f);
    hud.hurt = std::max(hud.hurt - dt, 0.0f);
    for (std::size_t i = 0; i < hud.feed.size(); ++i)
        if ((hud.feed_left[i] -= dt) <= 0.0f)
            hud.feed[i].clear();
    if (soldier.hits != hud.hits) {
        hud.hits = soldier.hits;
        hud.marker = 0.25f;
        hud.brought_down = false;
    }
    if (told && brings_down(soldier.notice)) {
        hud.marker = 0.45f;
        hud.brought_down = true;
        hud.own.push_back(soldier.notice == tactical::Notice::HeadShot ? "TOI  »  CIBLE  •  TÊTE"
            : soldier.notice == tactical::Notice::Silent ? "TOI  »  CIBLE  •  SILENCE" : "TOI  »  CIBLE");
    }
    // Another building.
    if (level.targets_down < hud.targets_down) {
        hud.targets_down = level.targets_down;
        hud.own.clear();
    }
    // shortcut: told by the count of robots down, a teammate's if the player
    // wasn't told first; per-player counts on the wire would be exact.
    for (; hud.targets_down < level.targets_down; ++hud.targets_down) {
        if (hud.own.empty()) {
            tell(hud, "ALLIÉ  »  CIBLE");
            continue;
        }
        tell(hud, hud.own.front());
        hud.own.erase(hud.own.begin());
    }
    if (health) {
        if (health->left < hud.health) {
            hud.hurt = 1.5f;
            hud.hurt_from = health->from;
        }
        hud.health = health->left;
    }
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
    int const seconds = static_cast<int>(level.time);
    std::snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    values->set("clock", text);
    std::snprintf(text, sizeof text, "BÂTIMENT N° %u", level.seed);
    values->set("building", text);
    std::snprintf(text, sizeof text, "Neutralise les cibles   %d / %d", level.targets_down, level.targets);
    values->set("objective", text);
    values->set("hint", online ? "Échap : pause et commandes   •   " + std::to_string(up) + " / " + std::to_string(players) + " debout"
                               : std::string("Échap : pause et commandes"));
    values->set("ammo", weapon->reloading > 0.0f ? std::string("--") : std::to_string(weapon->ammo));
    std::snprintf(text, sizeof text, "/ %d", tactical::Weapon::kMagazine);
    values->set("magazine", text);
    values->set("weapon", weapon->reloading > 0.0f ? "RECHARGEMENT" : "FUSIL   •   AUTO");
    values->set("ammo_ratio", weapon->reloading > 0.0f ? 1.0f - weapon->reloading / tactical::Weapon::kReloadTime
                                                       : static_cast<float>(weapon->ammo) / static_cast<float>(tactical::Weapon::kMagazine));
    values->set("charges", std::to_string(weapon->charges));
    if (health) {
        values->set("health", std::to_string(static_cast<int>(std::ceil(health->left))));
        values->set("health_ratio", health->left / 100.0f);
    }
    bool const told = soldier->notices != level.notices;
    if (told) {
        level.notices = soldier->notices;
        level.message_left = 1.2f;
    }
    follow(level, *soldier, health ? &*health : nullptr, told, dt);
    for (std::size_t i = 0; i < level.hud.feed.size(); ++i)
        values->set("feed" + std::to_string(i), level.hud.feed[i]);
    values->set("message", level.message_left > 0.0f ? text_of(soldier->notice) : "");
    values->set("prompt_key", soldier->can_take_down ? "V" : "E");
    values->set("prompt", down ? "" : soldier->can_take_down ? "Neutraliser en silence" : soldier->can_climb ? "Passer par-dessus" : "");
    {
        using enum tactical::Soldier::Stealth;
        values->set("stealth", soldier->stealth == Seen ? "REPÉRÉ" : soldier->stealth == Searched ? "ON TE CHERCHE" : "DISCRET");
        std::string room;
        auto& transform = sys.get<ecs::Transform>(level.player);
        if (auto const *in = transform ? level.building.room_at(transform->get_local_position()) : nullptr)
            room = tactical::name_of(in->kind);
        if (auto& bindings = sys.get<input::InputBindings>(level.player); bindings && (bindings->toggled & tactical::controls::kWalk))
            room += room.empty() ? "Marche lente" : "   •   Marche lente";
        values->set("room", room);
    }
    net::NetworkSummary link;
    if (auto network = sys.resource<net::Network>(); network.is_valid())
        link = network->summary();
    std::string banner, more;
    if (!level.simulates() && (level.round == 0 || link.state != "connected")) {
        banner = link.state == "disconnected" ? "Pas de réponse du serveur" : "Connexion au serveur...";
        more = link.address;
    } else if (level.paused) {
        banner = "Pause";
        more = "Échap : reprendre   •   A : quitter\n\n"
               "ZQSD : bouger   Maj : sprinter   A : marche lente, oui / non   Fn ou Ctrl : s'accroupir\n"
               "Alt / Espace : se pencher (appuyer encore : se redresser)   F3 : hitboxes\n"
               "E : sauter, passer une fenêtre   R : recharger\n"
               "Clic droit : viser   V : frapper, neutraliser par derrière   F : charge sur un mur de brique\n"
               "B : recommencer   N : autre bâtiment";
    } else if (level.lost) {
        banner = online ? "L'équipe est à terre" : "Tu es à terre";
        more = "B : recommencer   •   N : autre bâtiment";
    } else if (down && !level.won()) {
        banner = "Tu es à terre";
        more = "Les autres continuent";
    } else if (level.won()) {
        std::snprintf(text, sizeof text, "Bâtiment sécurisé en %d:%02d", seconds / 60, seconds % 60);
        banner = text;
        std::snprintf(text, sizeof text, "Précision : %d %%   •   N : bâtiment suivant", level.shots > 0 ? 100 * level.shots_hit / level.shots : 100);
        more = text;
    }
    values->set("banner", banner);
    values->set("banner_more", more);
}
