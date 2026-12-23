#include "Style.hpp"
#include <sstream>

namespace tactical {

std::string to_text(Style const& style)
{
    std::string text;
    for (int const value : { int(style.outfit), int(style.skin), int(style.weapon), int(style.loadout.primary), int(style.loadout.secondary), int(style.loadout.kit) })
        text += (text.empty() ? "" : " ") + std::to_string(value);
    return text;
}

Style style_from(std::string const& text)
{
    std::istringstream in(text);
    std::array<std::uint8_t, 6> read{};
    for (std::uint8_t& value : read) {
        unsigned number = 0;
        if (!(in >> number) || number > 255)
            return {};
        value = static_cast<std::uint8_t>(number);
    }
    Style const style{ read[0], read[1], read[2], { read[3], read[4], read[5] } };
    return exists(style) ? style : Style{};
}

}
