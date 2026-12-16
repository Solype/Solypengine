#include "ecs/SystemProfiler.hpp"
#include "ecs/ISystem.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <typeinfo>
#include <vector>
#if defined(__GNUG__)
#include <cxxabi.h>
#endif

namespace {

double to_ms(ecs::SystemProfiler::Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

std::string readable_name(ecs::ISystem const& system)
{
    char const *mangled = typeid(system).name();
#if defined(__GNUG__)
    int status = 0;
    char *demangled = abi::__cxa_demangle(mangled, nullptr, nullptr, &status);
    if (status == 0 && demangled) {
        std::string name = demangled;
        std::free(demangled);
        return name;
    }
#endif
    return mangled;
}

char const *phase_name(std::size_t phase)
{
    static char const *const names[] = { "Input", "PreTick", "Game", "Update", "Graphics", "Flush" };
    return names[phase];
}

}

namespace ecs {

SystemProfiler::SystemProfiler()
{
    if constexpr (!kEnabled)
        return;
    _active = true;
    if (char const *setting = std::getenv("SOLYPENGINE_PROFILE")) {
        double const seconds = std::atof(setting);
        _active = seconds > 0.0;
        if (_active)
            _interval_seconds = seconds;
    }
    _window_start = Clock::now();
    _last_frame_end = _window_start;
}

void SystemProfiler::record_system(ISystem const& system, SystemCategory category, Clock::duration duration)
{
    if (!active())
        return;
    double const ms = to_ms(duration);
    std::lock_guard<std::mutex> lock(_mutex);
    Stat &stat = _systems[&system];
    if (stat.calls == 0 && stat.name.empty()) {
        stat.name = readable_name(system);
        stat.category = category;
    }
    stat.total_ms += ms;
    stat.max_ms = std::max(stat.max_ms, ms);
    ++stat.calls;
}

void SystemProfiler::forget(ISystem const* system)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _systems.erase(system);
}

void SystemProfiler::record_phase(Phase phase, Clock::duration duration)
{
    if (!active())
        return;
    double const ms = to_ms(duration);
    PhaseStat &stat = _phases[static_cast<std::size_t>(phase)];
    stat.total_ms += ms;
    stat.max_ms = std::max(stat.max_ms, ms);
}

void SystemProfiler::end_frame()
{
    if (!active())
        return;
    Clock::time_point const now = Clock::now();
    _max_frame_ms = std::max(_max_frame_ms, to_ms(now - _last_frame_end));
    _last_frame_end = now;
    ++_frames;

    double const window = std::chrono::duration<double>(now - _window_start).count();
    if (window < _interval_seconds)
        return;
    print(window);

    std::lock_guard<std::mutex> lock(_mutex);
    for (auto &[system, stat] : _systems) {
        stat.total_ms = 0.0;
        stat.max_ms = 0.0;
        stat.calls = 0;
    }
    for (auto &phase : _phases)
        phase = {};
    _frames = 0;
    _max_frame_ms = 0.0;
    _window_start = now;
}

void SystemProfiler::print(double window_seconds) const
{
    if (_frames == 0)
        return;
    double const frames = static_cast<double>(_frames);
    double const frame_ms = window_seconds * 1000.0 / frames;

    std::vector<Stat const *> sorted;
    double game_sum_ms = 0.0;
    for (auto const& [system, stat] : _systems) {
        if (stat.calls == 0)
            continue;
        sorted.push_back(&stat);
        if (stat.category == SystemCategory::Game)
            game_sum_ms += stat.total_ms;
    }
    std::sort(sorted.begin(), sorted.end(), [](Stat const *l, Stat const *r) { return l->total_ms > r->total_ms; });

    std::printf("\n=== Systems: last %.1f s, %zu frames, %.2f ms/frame avg, %.2f max "
                "(Debug: ASan + -O0, compare relative numbers only) ===\n",
        window_seconds, _frames, frame_ms, _max_frame_ms);
    std::printf("  %-10s %9s %9s\n", "phase", "avg ms", "max ms");
    for (std::size_t p = 0; p < static_cast<std::size_t>(Phase::Count); ++p) {
        PhaseStat const& phase = _phases[p];
        std::printf("  %-10s %9.3f %9.3f", phase_name(p), phase.total_ms / frames, phase.max_ms);
        if (p == static_cast<std::size_t>(Phase::Game) && phase.total_ms > 0.0)
            std::printf("   systems sum %.3f ms -> %.2fx overlap%s",
                game_sum_ms / frames, game_sum_ms / phase.total_ms,
                game_sum_ms < phase.total_ms ? " (below 1: dispatch overhead beats the parallel gain)" : "");
        std::printf("\n");
    }
    std::printf("  %-44s %-9s %9s %9s %8s\n", "system", "category", "avg ms", "max ms", "% frame");
    for (Stat const *stat : sorted) {
        double const avg = stat->total_ms / frames;
        std::printf("  %-44.44s %-9s %9.3f %9.3f %7.1f%%\n",
            stat->name.c_str(), to_string(stat->category), avg, stat->max_ms, 100.0 * avg / frame_ms);
    }
    std::fflush(stdout);
}

}
