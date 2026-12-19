#pragma once

#include "ecs/Registry.hpp"
#include "scene/Scene.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// A game's scenes, one file each (ecs::Scene), and going from one to another:
//
//   auto scenes = sys.resource<scenes::Scenes>();
//   scenes->open("arena");     // instead of what is there
//   scenes->add("pause");      // over it
//   scenes->remove("pause");
//
// A scene is known by its file's name, without .json. Requests are carried
// out at the end of the frame, when no system runs.
namespace scenes {

// On an entity that stays, with its children, when another scene opens (the
// player, the HUD). Everything else goes, what systems made included.
struct Persistent {};

// Resource, the game's to emplace: it goes with the game's code.
struct Settings {
    // Where the files are, or were when they were built into the executable.
    std::string directory = "./games/scenes";
    // Which objects become entities, see ecs::Scene::instantiate. Empty: all.
    ecs::Scene::Filter accept;
    // Called once scene `name` is open or added, its entities there, no
    // system running: for what the game's code adds to it.
    std::function<void(ecs::registry& reg, std::string const& name)> opened;
};

// Resource. It outlives the game when that one is reloaded.
class Scenes {
public:
    struct Open {
        std::string name;
        std::unique_ptr<ecs::Scene> scene;
    };

    // --- From any system ---

    // Opens `name` in place of all that are open, or over again. If it can't
    // be read nothing changes, and error() says why.
    void open(std::string name);
    // Does nothing if it's open already.
    void add(std::string name);
    void remove(std::string name);

    // The one open() was given last; empty if none.
    std::string current() const;
    bool is_open(std::string const& name) const;
    // Every scene there is a file for, by name, as of the last change.
    std::vector<std::string> names() const;
    // Why the last request failed; empty if it didn't.
    std::string error() const;

    // --- Between frames, or in on_init ---

    // For a game's on_init: opens `usual` at once. With the editor open, it's
    // the scene being edited instead, `level` to begin with.
    void begin(ecs::registry& reg, std::string const& usual, std::string const& level);
    // Carries out the requests. ScenesSystem has it called.
    void apply(ecs::registry& reg);
    bool has_requests() const;

    // How many times entities went: an entity kept from before may be
    // another one now.
    std::uint64_t changes() const;

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // --- For the editor, from Update systems ---

    std::vector<Open> const& all() const;
    // The one `entity` is part of, nullptr if it's in none.
    ecs::Scene *of(ecs::registry& reg, ecs::entity const& entity) const;
    // Where new objects go: the one open() was given, or activate().
    // nullptr if none is open.
    ecs::Scene *active() const;
    std::string active_name() const;
    void activate(std::string const& name);

    // Whether `name` has changes that aren't in its file, open or not.
    bool modified(ecs::registry& reg, std::string const& name) const;
    // Writes all that do. false, with the reason, if one couldn't be.
    bool save(ecs::registry& reg, std::string& error);
    // Makes the file of a new scene, a copy of the active one or empty.
    // Doesn't open it. false, with the reason, if it couldn't.
    bool create(std::string const& name, bool copy, std::string& error);

    // What begin() opens: `name` (empty: its `level`), or with nullopt its
    // `usual`.
    void edit(std::optional<std::string> name);
#endif

private:
    struct Request {
        enum class Kind { Open, Add, Remove };
        Kind kind;
        std::string name;
    };

    std::string path_of(std::string const& name) const;
    void read_names();
    bool carry_out(ecs::registry& reg, Request const& request);
    // Deletes what `goes` says yes to, with its children, except what is
    // persistent.
    void delete_entities(ecs::registry& reg, std::function<bool(ecs::entity)> const& goes);

    std::vector<Request> _requests;
    std::vector<Open> _open;
    std::string _directory;
    std::vector<std::string> _names;
    std::string _error;
    std::uint64_t _changes = 0;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    std::string _active;
    std::optional<std::string> _edited;
#endif
};

}
