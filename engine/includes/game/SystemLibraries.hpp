#pragma once

#ifdef SOLYPENGINE_EDITOR_TOOLS

#include "ecs/Declarations.hpp"
#include <chrono>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

// The editor's build: each system of the game (src/systems/*.cpp) is a
// library of its own (cmake/SplitSystems.cmake), in ./games/<game>.systems/.
// One that is rebuilt while the game runs takes the place of the running
// one; entities, resources and the other systems stay as they are.
//
// Only for code: the game and its systems share the components in memory, so
// they must come from the same headers. A system built from others is left
// aside, the one running goes on, until the game is loaded again.
class SystemLibraries {
public:
    SystemLibraries() = default;
    SystemLibraries(SystemLibraries const&) = delete;
    SystemLibraries& operator=(SystemLibraries const&) = delete;
    ~SystemLibraries();

    // Opens every library of `directory`. `headers`: the fingerprint of the
    // headers the game was built from. `game`: what the game's own library
    // declares.
    void open(std::filesystem::path directory, std::string headers, ecs::Declarations game);

    // The game's and its systems' together.
    ecs::Declarations const& declarations() const { return _all; }

    // Whether it's time to look at the directory again.
    bool is_due();

    // Takes the libraries added, rebuilt or removed since. Between frames
    // only, the game's owner set (registry::begin_owner).
    void refresh(ecs::registry& reg);

    // Closes them all, those replaced included. Once the game's entities,
    // systems and resources are gone, before closing the game's library.
    void close();

private:
    struct Library {
        std::filesystem::file_time_type written;
        // What it declares itself; nothing if it couldn't be taken.
        std::vector<ecs::Declarations::System> systems;
    };

    std::map<std::string, std::filesystem::file_time_type> scan() const;
    // false if it couldn't be taken, which is reported.
    bool load(std::string const& name, ecs::Declarations& declared);
    void gather();

    std::filesystem::path _directory;
    std::string _headers;
    ecs::Declarations _game;
    ecs::Declarations _all;
    std::map<std::string, Library> _libraries;
    // Kept open once replaced: components and resources may still hold
    // something of theirs (a literal, a function).
    std::vector<void *> _opened;
    std::size_t _copies = 0;
    std::chrono::steady_clock::time_point _next_look;
};

#endif
