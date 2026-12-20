#include "GameSystem.hpp"
#include "WeaponSystem.hpp"
#include <cstdio>

void GameSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<WeaponSystem>();
}

void GameSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    using input::KeyCode;
    auto locked = sys.resource<tactical::Level>().operator->();
    tactical::Level& level = *locked.operator->();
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
        std::uint32_t const seed = again ? level.seed : tactical::random_seed();
        state->between_frames.push_back([seed](ecs::registry& reg) { tactical::build_level(reg, seed); });
    }
    // Ticks go on, of no length.
    state->time_scale = level.paused ? 0.0f : 1.0f;
    if (auto& bindings = sys.get<input::InputBindings>(level.player))
        bindings->enabled = !level.paused;
    if (auto window = sys.resource<renderer::WindowInfo>(); window.is_valid())
        window->cursor_mode = level.paused ? renderer::WindowInfo::CursorMode::Visible : renderer::WindowInfo::CursorMode::Locked;

    if (!level.won())
        level.time += dt;
    level.message_left -= dt;

    auto values = sys.resource<ui::Values>();
    auto& weapon = sys.get<tactical::Weapon>(level.player);
    if (!values.is_valid() || !weapon)
        return;
    char text[160];
    std::snprintf(text, sizeof text, "Cibles : %d / %d    Temps : %.1f s    Bâtiment n° %u", level.targets_down, level.targets,
        static_cast<double>(level.time), level.seed);
    values->set("objective", text);
    if (weapon->reloading > 0.0f)
        std::snprintf(text, sizeof text, "Recharge...   Charges : %d", weapon->charges);
    else
        std::snprintf(text, sizeof text, "%d / %d   Charges : %d", weapon->ammo, tactical::Weapon::kMagazine, weapon->charges);
    values->set("ammo", text);
    values->set("help", "ZQSD : bouger   Maj : marcher   Clic : tirer   Clic droit : viser   R : recharger\n"
                        "F : charge sur un mur clair   B : recommencer   N : autre bâtiment   Échap : pause");
    values->set("message", level.message_left > 0.0f ? level.message : "");
    if (level.paused) {
        std::snprintf(text, sizeof text, "Pause\nÉchap : reprendre   A : quitter");
    } else if (level.won()) {
        std::snprintf(text, sizeof text, "Bâtiment sécurisé en %.1f s\nPrécision : %d %%   N : bâtiment suivant",
            static_cast<double>(level.time), level.shots > 0 ? 100 * level.shots_hit / level.shots : 100);
    } else {
        text[0] = '\0';
    }
    values->set("banner", text);
}
