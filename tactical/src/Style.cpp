#include "Style.hpp"
#include <sstream>

namespace tactical {

std::string to_text(Style const& style)
{
    std::string text;
    for (int const value : { int(style.outfit), int(style.skin), int(style.weapon), int(style.loadout.primary), int(style.loadout.secondary), int(style.loadout.kit),
             int(style.loadout.primary_sight), int(style.loadout.secondary_sight) })
        text += (text.empty() ? "" : " ") + std::to_string(value);
    return text;
}

Style style_from(std::string const& text)
{
    std::istringstream in(text);
    Style style;
    Loadout& loadout = style.loadout;
    for (std::uint8_t *const value : { &style.outfit, &style.skin, &style.weapon, &loadout.primary, &loadout.secondary, &loadout.kit, &loadout.primary_sight, &loadout.secondary_sight }) {
        unsigned number = 0;
        if (!(in >> number)) {
            // From before there was as much to pick: the rest as it comes.
            if (in.eof())
                break;
            return {};
        }
        if (number > 255)
            return {};
        *value = static_cast<std::uint8_t>(number);
    }
    return exists(style) ? style : Style{};
}

}
