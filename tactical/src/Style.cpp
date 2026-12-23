#include "Style.hpp"
#include <sstream>

namespace tactical {

std::string to_text(Style const& style)
{
    return std::to_string(style.outfit) + ' ' + std::to_string(style.skin) + ' ' + std::to_string(style.weapon);
}

Style style_from(std::string const& text)
{
    std::istringstream in(text);
    unsigned outfit = 0, skin = 0, weapon = 0;
    if (!(in >> outfit >> skin >> weapon) || outfit > 255 || skin > 255 || weapon > 255)
        return {};
    Style const style{ static_cast<std::uint8_t>(outfit), static_cast<std::uint8_t>(skin), static_cast<std::uint8_t>(weapon) };
    return exists(style) ? style : Style{};
}

}
