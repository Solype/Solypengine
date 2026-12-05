#pragma once

#include <cstdint>
#include <string>

namespace stats {

// How long the engine has run: simulation ticks and rendered frames,
// counted by the stats plugin's systems. Registered by the plugin.
struct TickStats {
    std::uint64_t ticks = 0;
    std::uint64_t frames = 0;
};

// "1234 ticks, 1200 frames" — defined in libstats, so a plugin calling it
// has to link against it (see stats_report).
std::string describe(TickStats const& stats);

}
