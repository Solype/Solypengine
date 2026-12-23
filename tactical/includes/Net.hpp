#pragma once

#include "Level.hpp"
#include "net/Replication.hpp"
#include <algorithm>
#include <deque>
#include <iterator>
#include <span>
#include <vector>

// Several players in the same building, against the robots.
//
// The server (--server, with or without a window) is the only one to play
// the robots, the bullets, the charges and the walls. It sends:
// - at every tick, what changed (net::Replication) of the players, robots,
//   crates, charges, and of the Mission, whose seed makes the same building
//   on every side;
// - the blocks taken out, reliably, each with the round it is of;
// - what is only seen and heard (Effect).
// A client moves its own player at once, with the same SoldierSystem and
// physics, and sends its inputs (net::InputBuffer) and where each took it
// (Moved). The server believes it when that can be (NetSendSystem): it may be
// slow, or miss inputs, without pulling anybody back. Else it says where it
// has it, and the client adds the difference to where it is now
// (NetReceiveSystem). It shoots at once too, but only for the eyes: what
// is hit is the server's to say.
//
// The others reach a client late. It says which of the server's ticks it had
// on its screen (Moved::seen), and the server puts the other players back
// where they were then to judge its bullets and blows (as_seen).
// shortcut: not the robots nor the crates, taken where they are now; keep
// their past too if shots at running robots miss online.
namespace tactical {

// The same on both sides.
namespace wire {
inline constexpr std::uint16_t kTransform = 1;
inline constexpr std::uint16_t kSoldier = 2;
inline constexpr std::uint16_t kTarget = 3;
inline constexpr std::uint16_t kAnimation = 4;
inline constexpr std::uint16_t kCrate = 5;
inline constexpr std::uint16_t kCharge = 6;
inline constexpr std::uint16_t kMission = 7;

inline constexpr std::uint8_t kEffects = net::kFirstGameMessage;
inline constexpr std::uint8_t kBroken = net::kFirstGameMessage + 1;
// Client to server: another building (1 byte: the same one again or not).
inline constexpr std::uint8_t kBuild = net::kFirstGameMessage + 2;
// Client to server: its last Moved, again in case one is lost.
inline constexpr std::uint8_t kMoved = net::kFirstGameMessage + 3;
// Client to server: its Style, until the server says the same (write_style).
inline constexpr std::uint8_t kStyle = net::kFirstGameMessage + 4;
inline constexpr std::size_t kMovedRepeated = 6;
}

void register_replication(net::Replication& replication);

// In as many messages as it takes. Reading: false if malformed.
std::vector<net::Bytes> write_effects(std::vector<Effect> const& effects);
bool read_effects(std::span<std::uint8_t const> message, std::vector<Effect>& effects);
std::vector<net::Bytes> write_broken(Broken const& broken);
bool read_broken(std::span<std::uint8_t const> message, Broken& broken);

// Of the same round, oldest first.
net::Bytes write_style(Style const& style);
bool read_style(std::span<std::uint8_t const> message, Style& style);
net::Bytes write_moved(std::vector<Moved> const& moves);
bool read_moved(std::span<std::uint8_t const> message, std::vector<Moved>& moves);

// Where a player was, and how it stood, at a tick of the server's: between two
// of those kept, and no older. `now` if it is still to come, or 0.
inline Past as_seen(std::deque<Past> const& past, double seen, Past const& now)
{
    if (seen <= 0.0 || past.empty() || seen >= static_cast<double>(past.back().tick))
        return now;
    auto const after = std::ranges::find_if(past, [seen](Past const& one) { return static_cast<double>(one.tick) > seen; });
    if (after == past.begin())
        return past.front();
    Past const& from = *std::prev(after);
    float const part = static_cast<float>((seen - from.tick) / (after->tick - from.tick));
    // Its stance as of the tick before: a client only blends where it is.
    return { from.tick, glm::mix(from.position, after->position, part), from.stance };
}

// For ecs::SystemSetup::only_if.
bool simulates(ecs::registry& reg);
bool has_screen(ecs::registry& reg);

}
