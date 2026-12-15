#pragma once

#include "components/Transform.hpp"
#include "ecs/ComponentInfo.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ecs {

// On the entities that are part of the Scene: which of its objects they
// are. Put there by Scene, never by hand.
struct SceneObject {
    explicit SceneObject(std::uint32_t object) : id(object) {}
    std::uint32_t id;
};

// A level as data: objects, their components and fields, read from and
// written to JSON through registry::describe_component's descriptions. A
// game emplaces it as a resource, reads its file into it, then
// instantiate()s it; the editor edits and saves whatever Scene it finds.
//
// It holds how things *start*, apart from the entities made from it: what
// the simulation does to them (a crate shoved away) never comes back
// here, only what record_*() is told about. So saving in the middle of a
// game is fine.
//
// The file:
//
//   { "version": 1,
//     "entities": [
//       { "id": 3, "name": "Sun", "parent": 1,
//         "components": { "components3d::Light": { "type": "Directional", "range": 300.0 } } } ] }
//
// `name` and `parent` (an object's id) are optional. A field left out has
// its component's default. Rotations are quaternions, [w, x, y, z];
// colors [r, g, b, a] from 0 to 1; enums their label; assets what they are
// registered with ({ "model": "./games/Robot.glb" }). What this build
// doesn't know (a component whose plugin is missing) is reported, skipped,
// and kept as it is when saving.
class Scene {
public:
    Scene();
    ~Scene();
    Scene(Scene const&) = delete;
    Scene& operator=(Scene const&) = delete;

    // Where save() writes; empty: nowhere. The game's to set.
    std::string path;
    // For the editor to show after a save, if there is more to know. The
    // game's to set too.
    std::string saved_note;

    // Replaces everything with `text`'s objects (no entity is made). On
    // failure, says why in `error` and leaves the scene as it was.
    bool parse(std::string_view text, std::string& error);
    // The same from a file.
    bool load(std::string const& file, std::string& error);
    std::string to_json() const;
    // To `path`. The file is replaced at once, never left half-written.
    bool save(std::string& error);
    // Recorded something since the last parse() or save().
    bool modified() const;

    // Creates the entities of the objects `accept` says yes to, given the
    // names of their components (all of them without `accept`). Returns
    // what couldn't be done, one line each. Setup code or Update systems
    // only, like everything below taking a registry.
    using Filter = std::function<bool(std::vector<std::string> const& components)>;
    std::vector<std::string> instantiate(registry& reg, Filter const& accept = {});

    std::size_t object_count() const;

    // Where `object` starts, for a game putting things back in place.
    // Empty if it's gone from the scene or has no Transform.
    std::optional<Transform> start_transform(SceneObject const& object) const;

    // --- Editing ---
    // Whether `entity` is one of this scene's.
    bool contains(registry& reg, entity const& entity) const;
    // Makes `entity` part of the scene as it is now. Its parent must be in
    // the scene, or be nobody. Returns the names of the components left
    // out, for want of a description.
    std::vector<std::string> add(registry& reg, entity const& entity);
    // Takes `entity` and its children out of the scene. The entities stay.
    void remove(registry& reg, entity const& entity);
    // Take the component's (the field's) current value as its starting
    // one. No-op for an entity that isn't in the scene.
    void record_component(registry& reg, entity const& entity, ComponentInfo const& info);
    void record_field(registry& reg, entity const& entity, ComponentInfo const& info, FieldInfo const& field);
    void record_name(registry& reg, entity const& entity);
    void forget_component(registry& reg, entity const& entity, ComponentInfo const& info);

private:
    // The JSON itself: its library stays out of this header.
    struct Data;
    std::unique_ptr<Data> _data;
};

}
