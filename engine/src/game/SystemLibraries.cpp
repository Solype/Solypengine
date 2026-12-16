#include "game/SystemLibraries.hpp"

#ifdef SOLYPENGINE_EDITOR_TOOLS

#include "ecs/Registry.hpp"
#include "environment/loader/DLLoader.hpp"
#include <algorithm>
#include <cstdio>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace {

constexpr auto kLookEvery = std::chrono::milliseconds(500);
constexpr char const *kExtension = ".so";

}

SystemLibraries::~SystemLibraries()
{
    close();
}

std::map<std::string, fs::file_time_type> SystemLibraries::scan() const
{
    std::map<std::string, fs::file_time_type> found;
    std::error_code error;
    for (fs::directory_iterator it(_directory, error), end; !error && it != end; it.increment(error)) {
        fs::path const& path = it->path();
        std::string const name = path.stem().string();
        // Not our copies, see load().
        if (path.extension() != kExtension || name.starts_with('.'))
            continue;
        std::error_code gone;
        auto const written = fs::last_write_time(path, gone);
        if (!gone)
            found.emplace(name, written);
    }
    return found;
}

bool SystemLibraries::load(std::string const& name, ecs::Declarations& declared)
{
    // A copy under a new name: the system gives back the library it already
    // has for a name it knows. Not needed as a file once it's open.
    fs::path const copy = _directory / ("." + name + "." + std::to_string(++_copies) + "."
        + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + kExtension);
    std::error_code error;
    fs::copy_file(_directory / (name + kExtension), copy, error);
    if (error) {
        std::fprintf(stderr, "System %s: %s\n", name.c_str(), error.message().c_str());
        return false;
    }
    void *library = DLLdr::detail::open_library(copy.string(), true);
    fs::remove(copy, error);
    if (!library) {
        std::fprintf(stderr, "System %s not loaded: the running game lacks something it needs. "
                             "Once everything is built, reload the game (Stop in the editor)\n", name.c_str());
        return false;
    }

    auto const headers = reinterpret_cast<char const *(*)()>(
        DLLdr::detail::find_symbol(library, "solypengine_shared_headers"));
    auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(
        DLLdr::detail::find_symbol(library, "solypengine_declarations"));
    if (!headers || !find || _headers != headers()) {
        std::fprintf(stderr, "System %s not loaded: the game's headers aren't those the running game was built from. "
                             "Once everything is built, reload the game (Stop in the editor)\n", name.c_str());
        DLLdr::detail::close_library(library);
        return false;
    }
    _opened.push_back(library);
    declared = *find();
    // It includes the headers of systems that are in the game's library.
    std::erase_if(declared.systems, [&](auto const& system) {
        return std::any_of(_game.systems.begin(), _game.systems.end(),
            [&](auto const& other) { return other.name() == system.name(); });
    });
    if (declared.systems.empty())
        std::fprintf(stderr, "System %s: there is no SYSTEM(%s, ...) in its library\n", name.c_str(), name.c_str());
    return true;
}

void SystemLibraries::gather()
{
    _all.systems = _game.systems;
    for (auto const& [name, library] : _libraries)
        _all.systems.insert(_all.systems.end(), library.systems.begin(), library.systems.end());
}

void SystemLibraries::open(fs::path directory, std::string headers, ecs::Declarations game)
{
    close();
    _directory = std::move(directory);
    _headers = std::move(headers);
    _game = std::move(game);
    _all = _game;
    for (auto const& [name, written] : scan()) {
        ecs::Declarations declared;
        load(name, declared);
        // The game's headers declare the same: the first one counts.
        _all.components.insert(_all.components.end(), declared.components.begin(), declared.components.end());
        _libraries[name] = { written, std::move(declared.systems) };
    }
    gather();
    std::printf("Loaded %zu systems from %s\n", _libraries.size(), _directory.string().c_str());
}

bool SystemLibraries::is_due()
{
    auto const now = std::chrono::steady_clock::now();
    if (_directory.empty() || now < _next_look)
        return false;
    _next_look = now + kLookEvery;
    return true;
}

void SystemLibraries::refresh(ecs::registry& reg)
{
    auto const unload = [&reg](std::vector<ecs::Declarations::System> const& systems,
                            std::vector<ecs::Declarations::System> const& kept) {
        for (auto const& system : systems) {
            std::string const name = system.name();
            if (std::any_of(kept.begin(), kept.end(), [&](auto const& one) { return one.name() == name; }))
                continue;
            if (auto const id = reg.systems().find_system(name))
                reg.unload_system(*id);
            std::printf("Removed system: %s\n", name.c_str());
        }
    };

    auto const found = scan();
    for (auto it = _libraries.begin(); it != _libraries.end();) {
        if (found.contains(it->first)) {
            ++it;
            continue;
        }
        unload(it->second.systems, {});
        it = _libraries.erase(it);
        gather();
    }
    for (auto const& [name, written] : found) {
        auto const known = _libraries.find(name);
        if (known != _libraries.end() && known->second.written == written)
            continue;
        Library& library = _libraries[name];
        // Taken or not: said once.
        library.written = written;
        ecs::Declarations declared;
        if (!load(name, declared))
            continue;
        unload(library.systems, declared.systems);
        library.systems = std::move(declared.systems);
        gather();
        for (auto const& system : library.systems)
            if (_all.replace_system(reg, system))
                std::printf("Reloaded system: %s\n", system.name().c_str());
    }
    std::fflush(stdout);
}

void SystemLibraries::close()
{
    _libraries.clear();
    _all = {};
    _game = {};
    _directory.clear();
    for (void *library : _opened)
        DLLdr::detail::close_library(library);
    _opened.clear();
}

#endif
