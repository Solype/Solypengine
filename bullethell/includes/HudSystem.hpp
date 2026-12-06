#pragma once

#include "GameFlow.hpp"
#include "Health.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "net/Network.hpp"
#include <array>

// Everything drawn on screen that isn't the 3D world: the in-game HUD
// (scores, health bar, controls reminder) and the menu/pause/game-over
// screens (dimmed backdrop, title, subtitle, entries, key hints). All of
// it is plain 2d components — with a 3D camera active, the renderer draws
// those as a screen-space overlay.
//
// The entities are created once (create_entities, from on_init); every
// frame this only rewrites their text/size/color and shows or hides them
// for the current GameFlow phase.
class HudSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, components2d::Text, components2d::Rect, components2d::Visibility, bullethell::Health>,
    ecs::Resources<bullethell::GameFlow, bullethell::Stats, net::Network>
> {
public:
    struct Entities {
        ecs::entity stats;
        ecs::entity health_label;
        ecs::entity health_back;
        ecs::entity health_fill;
        ecs::entity controls;
        ecs::entity backdrop;
        ecs::entity title;
        ecs::entity subtitle;
        std::array<ecs::entity, bullethell::kMaxMenuEntries> entries;
        ecs::entity hint;
    };

    static Entities create_entities(ecs::registry &reg, float screen_width, float screen_height);

    HudSystem(ecs::entity player, Entities entities);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    void set_visible(Accessor &sys_con, ecs::entity entity, bool visible);
    void set_text(Accessor &sys_con, ecs::entity entity, char const *content);

    ecs::entity _player;
    Entities _entities;
};
