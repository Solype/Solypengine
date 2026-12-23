#pragma once

#include "Arsenal.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <array>
#include <cstdint>
#include <string>

// What a player picks in the menu's "Personnaliser": what it goes in with, and
// what it looks like, the same model in other colors. Sent to the others, see
// Net.hpp.
namespace tactical {

struct Style {
    std::uint8_t outfit = 0;
    std::uint8_t skin = 0;
    std::uint8_t weapon = 0;
    Loadout loadout;
    bool operator==(Style const&) const = default;
};

namespace style {

struct Pair {
    char const *name;
    renderer::Color main;
    renderer::Color dark;
};

// The first of each: the models' own colors.
inline constexpr std::array kOutfits{
    Pair{ "Bleu nuit", { 0.17f, 0.205f, 0.27f }, { 0.085f, 0.088f, 0.095f } },
    Pair{ "Noir", { 0.07f, 0.072f, 0.08f }, { 0.045f, 0.046f, 0.05f } },
    Pair{ "Olive", { 0.21f, 0.25f, 0.12f }, { 0.10f, 0.10f, 0.07f } },
    Pair{ "Sable", { 0.55f, 0.44f, 0.29f }, { 0.24f, 0.19f, 0.13f } },
    Pair{ "Gris", { 0.42f, 0.44f, 0.46f }, { 0.13f, 0.135f, 0.145f } },
    Pair{ "Bordeaux", { 0.34f, 0.06f, 0.08f }, { 0.085f, 0.07f, 0.075f } },
};
struct Skin {
    char const *name;
    renderer::Color color;
};
inline constexpr std::array kSkins{
    Skin{ "Mate", { 0.494f, 0.334f, 0.191f } },
    Skin{ "Claire", { 0.72f, 0.50f, 0.36f } },
    Skin{ "Très claire", { 0.84f, 0.64f, 0.52f } },
    Skin{ "Brune", { 0.31f, 0.18f, 0.10f } },
    Skin{ "Foncée", { 0.15f, 0.085f, 0.055f } },
};
inline constexpr std::array kWeapons{
    Pair{ "Noir", { 0.13f, 0.135f, 0.145f }, { 0.075f, 0.078f, 0.085f } },
    Pair{ "Sable", { 0.55f, 0.44f, 0.29f }, { 0.20f, 0.17f, 0.12f } },
    Pair{ "Olive", { 0.21f, 0.25f, 0.12f }, { 0.09f, 0.10f, 0.06f } },
    Pair{ "Blanc", { 0.72f, 0.74f, 0.76f }, { 0.20f, 0.21f, 0.22f } },
    Pair{ "Rouge", { 0.50f, 0.05f, 0.05f }, { 0.075f, 0.078f, 0.085f } },
};

}

inline bool exists(Style const& style)
{
    return style.outfit < style::kOutfits.size() && style.skin < style::kSkins.size() && style.weapon < style::kWeapons.size()
        && exists(style.loadout);
}

// In the order of the materials of player.glb, and of arms_*.glb: cloth, gear, skin.
inline components3d::MaterialColors body_colors(Style const& style)
{
    auto const& outfit = style::kOutfits[style.outfit];
    return { { outfit.main, outfit.dark, style::kSkins[style.skin].color } };
}
// Of held_*.glb: what is most of the gun comes first.
inline components3d::MaterialColors weapon_colors(Style const& style)
{
    auto const& weapon = style::kWeapons[style.weapon];
    return { { weapon.main, weapon.dark } };
}

// As kept in a file: "2 0 1 3 0 2 3 0", in the order of Style. What isn't one gives the first of each.
std::string to_text(Style const& style);
Style style_from(std::string const& text);

}
