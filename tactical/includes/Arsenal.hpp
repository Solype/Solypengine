#pragma once

#include "Building.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>

// The guns, and what a player goes in with: picked in the menu, checked by
// the server (Net.hpp).
namespace tactical {

struct Gun {
    char const *name;
    char const *label; // in the HUD
    char const *about; // in the menu
    // Of models/make_player.py: the gun, and the arms that hold it.
    char const *model;
    char const *arms;
    int magazine;
    float reload;   // seconds
    float interval; // between two shots, seconds
    bool automatic;
    int pellets;
    // Times damage_to(), for each pellet.
    float damage;
    // Of the bullets, at the hip; none down the sights with a single pellet.
    float spread;
    float kick;
    Punch punch;
    float speed; // times the player's
    // Of the view down a sight that doesn't zoom, degrees.
    float fov;
    // Of kSights: the one it comes with, and how big they are on it.
    std::uint8_t sight;
    float sight_size;
    // From the right wrist, as printed by make_player.py.
    glm::vec3 in_hands;
    // In player.glb, the first of its six: see player::Hold.
    int clip;
};

inline constexpr std::array kGuns{
    Gun{ "Fusil d'assaut", "FUSIL   •   AUTO", "30 coups, polyvalent", "./games/tactical/held_rifle.glb", "./games/tactical/arms_rifle.glb",
        30, 1.8f, 0.1f, true, 1, 1.0f, 0.02f, 1.0f, {}, 1.0f, 48.0f, 0, 1.0f, { -17.76f, 1.72f, 12.23f }, 28 },
    Gun{ "Pistolet-mitrailleur", "PM   •   AUTO", "35 coups, rapide et léger, moins de dégâts", "./games/tactical/held_smg.glb", "./games/tactical/arms_smg.glb",
        35, 1.6f, 0.07f, true, 1, 0.65f, 0.028f, 0.7f, {}, 1.08f, 52.0f, 1, 1.0f, { -21.81f, 2.47f, 11.34f }, 34 },
    Gun{ "Fusil à pompe", "POMPE", "6 cartouches, ouvre les murs de brique", "./games/tactical/held_shotgun.glb", "./games/tactical/arms_shotgun.glb",
        6, 2.6f, 0.75f, false, 8, 0.45f, 0.05f, 3.0f, { 2, 0 }, 1.0f, 55.0f, 1, 1.0f, { -13.45f, 0.83f, 17.89f }, 40 },
    Gun{ "Fusil de précision", "PRÉCISION", "5 coups, un impact perce la brique", "./games/tactical/held_sniper.glb", "./games/tactical/arms_sniper.glb",
        5, 2.8f, 1.1f, false, 1, 2.6f, 0.06f, 4.0f, { 4, 0 }, 0.9f, 48.0f, 3, 1.0f, { -15.65f, 1.33f, 12.93f }, 46 },
    Gun{ "Pistolet", "PISTOLET", "15 coups, précis", "./games/tactical/held_pistol.glb", "./games/tactical/arms_pistol.glb",
        15, 1.2f, 0.14f, false, 1, 0.8f, 0.015f, 1.2f, {}, 1.08f, 55.0f, 0, 0.75f, { -12.13f, 0.83f, 6.66f }, 52 },
    Gun{ "PM compact", "PM COMPACT", "25 coups, très rapide, faible de loin", "./games/tactical/held_smg_compact.glb", "./games/tactical/arms_smg_compact.glb",
        25, 1.5f, 0.065f, true, 1, 0.5f, 0.035f, 0.7f, {}, 1.08f, 55.0f, 0, 1.0f, { -17.66f, 1.71f, 12.05f }, 58 },
};
// Of kGuns.
inline constexpr std::array<std::size_t, 4> kPrimaries{ 0, 1, 2, 3 };
inline constexpr std::array<std::size_t, 2> kSecondaries{ 4, 5 };

// On any gun. What each shows, in the middle of the screen: add_hud, Hud.cpp.
struct Sight {
    char const *name;
    char const *about;
    char const *model;
    float zoom;
    // Seen through it: kScopeViewPath instead of the gun.
    bool scope;
};
inline constexpr char const *kScopeViewPath = "./games/tactical/sight_scope_view.glb";
inline constexpr std::array kSights{
    Sight{ "Point rouge", "vue dégagée", "./games/tactical/sight_dot.glb", 1.0f, false },
    Sight{ "Holographique", "cercle et point, fenêtre large", "./games/tactical/sight_holo.glb", 1.0f, false },
    Sight{ "Optique ×2", "chevron, moyenne distance", "./games/tactical/sight_combat.glb", 2.0f, false },
    Sight{ "Lunette ×3", "réticule fin, longue distance", "./games/tactical/sight_scope.glb", 3.0f, true },
};

struct Kit {
    char const *name;
    char const *about;
    int charges;
    float speed;
    // Times what it is hurt.
    float armor;
};
inline constexpr std::array kKits{
    Kit{ "Démolition", "4 charges", 4, 1.0f, 1.0f },
    Kit{ "Gilet lourd", "1 charge, un tiers de dégâts en moins, plus lent", 1, 0.93f, 0.67f },
    Kit{ "Léger", "2 charges, plus rapide", 2, 1.07f, 1.0f },
};

struct Loadout {
    std::uint8_t primary = 0;
    std::uint8_t secondary = 0;
    std::uint8_t kit = 0;
    // Of kSights, on the one and the other.
    std::uint8_t primary_sight = kGuns[kPrimaries[0]].sight;
    std::uint8_t secondary_sight = kGuns[kSecondaries[0]].sight;
    bool operator==(Loadout const&) const = default;
};
inline bool exists(Loadout const& loadout)
{
    return loadout.primary < kPrimaries.size() && loadout.secondary < kSecondaries.size() && loadout.kit < kKits.size()
        && loadout.primary_sight < kSights.size() && loadout.secondary_sight < kSights.size();
}
// `slot`: 0 for the primary, 1 for the secondary. Of kGuns.
inline std::size_t gun_in(Loadout const& loadout, int slot)
{
    return slot == 0 ? kPrimaries[loadout.primary] : kSecondaries[loadout.secondary];
}
// Of kSights.
inline std::size_t sight_in(Loadout const& loadout, int slot) { return slot == 0 ? loadout.primary_sight : loadout.secondary_sight; }
// Of the view when aiming, degrees.
inline float aimed_fov(Loadout const& loadout, int slot)
{
    float const half = glm::radians(kGuns[gun_in(loadout, slot)].fov) * 0.5f;
    return glm::degrees(2.0f * std::atan(std::tan(half) / kSights[sight_in(loadout, slot)].zoom));
}

}
