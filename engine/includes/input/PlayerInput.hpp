#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace input {

// What one player asks for on one simulation tick, independent of where
// it came from: filled from the keyboard and mouse on the machine that
// player sits at (input::InputBindings), and (later) from the network on a
// server. Simulation systems read this, never ButtonInput or raw input
// events, so they run the same whatever the source.
//
// Nothing here assumes a kind of game: the meaning of each bit of
// `buttons` and of each axis is up to the game (move forward, jump, fire;
// a camera yaw, a steering angle, a cursor position…).
struct PlayerInput {
    static constexpr std::size_t kAxisCount = 4;

    // Buttons held for this tick. A press shorter than a frame still
    // counts: the filling system includes ButtonInput's just_pressed.
    std::uint32_t buttons = 0;
    // `buttons` as the previous tick saw them. Written by the engine after
    // every tick (Core), never by the game.
    std::uint32_t previous_buttons = 0;

    // Analog values. They hold absolute values (an angle, a position), not
    // per-frame deltas: a frame that runs two ticks, or an input lost on
    // the network, never applies a movement twice or not at all.
    std::array<float, kAxisCount> axes{};

    // EngineState::tick this input was sampled for.
    std::uint64_t tick = 0;

    bool held(std::uint32_t button) const { return (buttons & button) != 0; }
    bool just_pressed(std::uint32_t button) const { return held(button) && !(previous_buttons & button); }
    bool just_released(std::uint32_t button) const { return !held(button) && (previous_buttons & button); }
};

}
