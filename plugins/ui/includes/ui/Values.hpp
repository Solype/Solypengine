#pragma once

#include "ecs/Entity.hpp"
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace ui {

// Resource: what the game has to show, by name, whatever the screens do with
// it (Label, Bar), and what the player typed (Field). It outlives the game
// when that one is reloaded.
//
//   values->set("kills", stats->kills);
class Values {
public:
    void set(std::string const& name, std::string text);
    void set(std::string const& name, double number);
    template<typename Number>
        requires std::is_arithmetic_v<Number>
    void set(std::string const& name, Number number) { set(name, static_cast<double>(number)); }
    void set(std::string const& name, char const *text) { set(name, std::string(text)); }

    bool has(std::string const& name) const;
    // A number with `decimals` of them. Empty if there is no such value.
    std::string text(std::string const& name, int decimals = 0) const;
    // 0 if there is none, or if it's a text.
    double number(std::string const& name) const;

    // `format` with the values in it, see Label. What there is no value for
    // is left as it is.
    std::string fill(std::string const& format) const;

private:
    std::map<std::string, std::variant<double, std::string>> _values;
};

struct Click {
    std::string action;
    ecs::entity button;
};

// Resource: the buttons chosen since the last take(), in order. Not an event:
// a frame may have no tick, and a game's systems would miss it.
//
//   for (auto const& click : clicks->take())
//       if (click.action == "play") ...
class Clicks {
public:
    void add(Click click) { _clicks.push_back(std::move(click)); }
    std::vector<Click> take() { return std::exchange(_clicks, {}); }

private:
    std::vector<Click> _clicks;
};

}
