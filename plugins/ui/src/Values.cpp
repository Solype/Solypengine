#include "ui/Values.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {

void Values::set(std::string const& name, std::string text) { _values[name] = std::move(text); }
void Values::set(std::string const& name, double number) { _values[name] = number; }

bool Values::has(std::string const& name) const { return _values.contains(name); }

std::string Values::text(std::string const& name, int decimals) const
{
    auto const found = _values.find(name);
    if (found == _values.end())
        return {};
    if (auto const *text = std::get_if<std::string>(&found->second))
        return *text;
    char buffer[400]; // the longest double has 309 digits
    std::snprintf(buffer, sizeof(buffer), "%.*f", std::clamp(decimals, 0, 9), std::get<double>(found->second));
    return buffer;
}

double Values::number(std::string const& name) const
{
    auto const found = _values.find(name);
    double const *number = found == _values.end() ? nullptr : std::get_if<double>(&found->second);
    return number && std::isfinite(*number) ? *number : 0.0;
}

std::string Values::fill(std::string const& format) const
{
    std::string filled;
    for (std::size_t at = 0; at < format.size();) {
        std::size_t const open = format.find('{', at);
        std::size_t const close = open == std::string::npos ? open : format.find('}', open);
        if (close == std::string::npos)
            return filled + format.substr(at);
        filled += format.substr(at, open - at);

        std::string name = format.substr(open + 1, close - open - 1);
        int decimals = 0;
        if (std::size_t const colon = name.find(':'); colon + 2 == name.size() && name[colon + 1] >= '0' && name[colon + 1] <= '9') {
            decimals = name[colon + 1] - '0';
            name.resize(colon);
        }
        filled += has(name) ? text(name, decimals) : format.substr(open, close - open + 1);
        at = close + 1;
    }
    return filled;
}

}
