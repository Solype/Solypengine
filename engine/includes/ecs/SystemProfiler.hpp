#pragma once

#include "ecs/SystemCategory.hpp"
#include <chrono>
#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>

namespace ecs {

class ISystem;

// How long each system and each phase of the frame took, logged to stdout
// as a table every few seconds — Debug builds only: with NDEBUG (Release)
// every method is an empty inline, nothing is measured or printed.
//
// Debug numbers are inflated (ASan + -O0, ~20x on the ECS hot paths) and
// not evenly across systems: use them to see where time goes relative to
// the rest and to spot spikes (max), never as absolute frame budgets.
// Set SOLYPENGINE_PROFILE=0 to turn it off, or
// SOLYPENGINE_PROFILE=<seconds> to change the interval (default 5).
//
// Game systems run in parallel, so the Game phase reports both its wall
// time and the sum of its systems' times: their ratio is how much the
// scheduler actually overlapped them.
class SystemProfiler {
public:
    using Clock = std::chrono::steady_clock;

    // PreTick and Game are summed over every tick of the frame (their max is
    // the slowest single tick); the others run once per frame.
    enum class Phase { Input, PreTick, Game, Update, Graphics, Flush, Count };

#ifdef NDEBUG
    static constexpr bool kEnabled = false;
#else
    static constexpr bool kEnabled = true;
#endif

    SystemProfiler();

    bool active() const { return kEnabled && _active; }

    // Thread-safe: Game systems report from the thread pool.
    void record_system(ISystem const& system, SystemCategory category, Clock::duration duration);
    // Main thread only.
    void record_phase(Phase phase, Clock::duration duration);
    // Drops a removed system's stats (another one may reuse its address).
    void forget(ISystem const* system);
    // Main thread, once per frame, after everything else: prints the
    // table once the interval has elapsed, then starts a new one.
    void end_frame();

private:
    struct Stat {
        std::string name;
        SystemCategory category = SystemCategory::Game;
        double total_ms = 0.0;
        double max_ms = 0.0;
        std::size_t calls = 0;
    };

    struct PhaseStat {
        double total_ms = 0.0;
        double max_ms = 0.0;
    };

    void print(double window_seconds) const;

    bool _active = false;
    double _interval_seconds = 5.0;
    std::mutex _mutex;
    std::unordered_map<ISystem const *, Stat> _systems;
    PhaseStat _phases[static_cast<std::size_t>(Phase::Count)];
    std::size_t _frames = 0;
    double _max_frame_ms = 0.0;
    Clock::time_point _window_start;
    Clock::time_point _last_frame_end;
};

}
