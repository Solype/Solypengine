#include "MenuSystem.hpp"
#include "Net.hpp"
#include <cstdio>
#include <exception>
#include <fstream>

using tactical::Level;
using tactical::Screen;

namespace {

void build(ecs::Resource<ecs::EngineState> state, std::uint32_t seed)
{
    state->between_frames.push_back([seed](ecs::registry& reg) { tactical::build_level(reg, seed); });
}

void pick(Level& level, std::uint8_t& chosen, std::size_t count)
{
    chosen = static_cast<std::uint8_t>((chosen + 1u) % count);
    std::ofstream file(level.style_file);
    if (!(file << tactical::to_text(level.style) << '\n'))
        std::fprintf(stderr, "Can't keep the player's style in %s\n", level.style_file.c_str());
}

// Back to the game. The robots come, or go, with a building started over.
void close(Level& level, ecs::Resource<ecs::EngineState> state)
{
    level.screen = Screen::None;
    if (level.simulates() && level.with_enemies != level.built_with_enemies)
        build(state, level.seed);
}

}

void MenuSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(tactical::has_screen);
}

bool MenuSystem::restart_network(Accessor& sys, net::Mode mode, std::string const& address)
{
    auto network = sys.resource<net::Network>();
    auto state = sys.resource<ecs::EngineState>();
    if (!network.is_valid())
        return false;
    // The launch options still count: a port, a simulated bad network...
    net::Options options = net::parse_options(state->arguments);
    options.mode = mode;
    options.server = address;
    try {
        network->restart(options, net::clock_seconds());
    } catch (std::exception const& error) {
        network->set_status(std::string("Impossible : ") + error.what());
        return false;
    }
    if (mode != net::Mode::Offline)
        network->set_status("");
    sys.resource<ui::Values>()->set("to_menu", mode == net::Mode::Offline ? "1" : "");
    state->library_requests.push_back({ ecs::LibraryRequest::Action::ReloadGame });
    return true;
}

void MenuSystem::activate(Accessor& sys, Level& level, std::string const& action)
{
    auto state = sys.resource<ecs::EngineState>();
    if (action == "play") {
        if (auto network = sys.resource<net::Network>(); network.is_valid())
            network->set_status("");
        close(level, state);
    } else if (action == "resume") {
        close(level, state);
    } else if (action == "host") {
        restart_network(sys, net::Mode::Server);
    } else if (action == "join") {
        level.screen = Screen::Join;
    } else if (action == "connect") {
        std::string const address = sys.resource<ui::Values>()->text("address");
        if (!address.empty())
            restart_network(sys, net::Mode::Client, address);
    } else if (action == "style") {
        level.screen = Screen::Style;
    } else if (action == "primary") {
        pick(level, level.style.loadout.primary, tactical::kPrimaries.size());
    } else if (action == "secondary") {
        pick(level, level.style.loadout.secondary, tactical::kSecondaries.size());
    } else if (action == "kit") {
        pick(level, level.style.loadout.kit, tactical::kKits.size());
    } else if (action == "outfit") {
        pick(level, level.style.outfit, tactical::style::kOutfits.size());
    } else if (action == "skin") {
        pick(level, level.style.skin, tactical::style::kSkins.size());
    } else if (action == "weapon") {
        pick(level, level.style.weapon, tactical::style::kWeapons.size());
    } else if (action == "back") {
        level.screen = Screen::Main;
    } else if (action == "again" || action == "next") {
        level.screen = Screen::None;
        build(state, action == "again" ? level.seed : tactical::random_seed());
    } else if (action == "robots") {
        level.with_enemies = !level.with_enemies;
    } else if (action == "hitboxes") {
        level.show_hitboxes = !level.show_hitboxes;
    } else if (action == "leave") {
        if (level.mode != net::Mode::Offline) {
            restart_network(sys, net::Mode::Offline);
        } else {
            level.screen = Screen::Main;
            build(state, tactical::random_seed());
        }
    } else if (action == "quit") {
        state->should_stop = true;
    }
}

void MenuSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto locked = sys.resource<Level>().operator->();
    Level& level = *locked.operator->();
    auto keys = sys.resource<input::ButtonInput<input::KeyCode>>();
    auto state = sys.resource<ecs::EngineState>();
    auto values = sys.resource<ui::Values>();
    auto clicks = sys.resource<ui::Clicks>();
    auto network = sys.resource<net::Network>();
    if (!keys.is_valid() || !state.is_valid() || !values.is_valid() || !clicks.is_valid())
        return;

    // Its server is gone, never answered, or refused it. Read from the
    // session, not from its events: whatever took them, it is still so.
    if (network.is_valid() && network->is_client() && network->summary().state == "disconnected") {
        network->set_status(level.round == 0 ? "Pas de réponse du serveur, ou il est plein" : "Déconnecté du serveur");
        restart_network(sys, net::Mode::Offline);
        return;
    }

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // The editor's Play: straight into the building.
    if (state->start_level) {
        state->start_level = false;
        close(level, state);
    }
#endif
    if (keys->just_pressed(input::KeyCode::Escape)) {
        if (level.screen == Screen::None)
            level.screen = Screen::Pause;
        else if (level.screen == Screen::Pause)
            close(level, state);
        else
            level.screen = Screen::Main;
    }
    for (ui::Click const& click : clicks->take())
        activate(sys, level, click.action);

    // What the boxes with a ShownWhen wait for.
    auto const show = [&](char const *name, bool shown) { values->set(name, shown ? "1" : ""); };
    show("hud", level.screen == Screen::None);
    show("menu_main", level.screen == Screen::Main);
    show("menu_join", level.screen == Screen::Join);
    show("menu_style", level.screen == Screen::Style);
    show("menu_pause", level.screen == Screen::Pause);
    show("own_game", level.simulates());
    values->set("status", network.is_valid() ? network->status() : std::string());
    // Read back by on_init.
    values->set("robots", level.with_enemies ? "oui" : "non");
    values->set("hitboxes", level.show_hitboxes ? "oui" : "non");
    values->set("style", tactical::to_text(level.style));
    {
        tactical::Gun const& primary = tactical::kGuns[tactical::gun_in(level.style.loadout, 0)];
        tactical::Gun const& secondary = tactical::kGuns[tactical::gun_in(level.style.loadout, 1)];
        tactical::Kit const& kit = tactical::kKits[level.style.loadout.kit];
        values->set("primary", primary.name);
        values->set("primary_about", primary.about);
        values->set("secondary", secondary.name);
        values->set("secondary_about", secondary.about);
        values->set("kit", kit.name);
        values->set("kit_about", kit.about);
    }
    values->set("outfit", tactical::style::kOutfits[level.style.outfit].name);
    values->set("skin", tactical::style::kSkins[level.style.skin].name);
    values->set("weapon_color", tactical::style::kWeapons[level.style.weapon].name);
}
