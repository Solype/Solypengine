#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <typeindex>
#include <vector>
#include <unordered_map>
#include <optional>
#include "ecs/ISystem.hpp"
#include "ecs/SystemCategory.hpp"

namespace ecs {

class SystemRunner;

class SystemManager {
public:
    using system = std::unique_ptr<ISystem>;

    class SystemId {
    public:
        bool operator==(SystemId const& other) const;

        void depends_on(SystemId const& other);
        void disable();
        void enable();
        bool is_enabled() const;
        // Only good as a key once the system is removed.
        ISystem const* address() const { return _ptr; }

    private:
        friend class SystemManager;
        SystemId(SystemManager* manager, ISystem* ptr);

        ISystem* _ptr;
        SystemManager* _manager;
    };

    SystemManager() = default;

    SystemId add_system(system sys);

    // Finds a previously-added system by its concrete type — e.g. so game
    // code can depends_on() a native system (CollisionSystem) it didn't
    // register itself and has no other handle to. Component-conflict
    // layering never orders two systems that share only a resource or an
    // event (no component), so a consumer that must run after a specific
    // producer within the same frame needs this, not luck of the layering
    // draw. std::nullopt if no system of that type was added.
    template<typename T>
    std::optional<SystemId> find_system();

    // The same from its type's name ("bullethell::HudSystem"): for a type
    // whose code is in a library this one doesn't link.
    std::optional<SystemId> find_system(std::string_view type_name);

    // `sys` runs instead of `old` from now on: at its place among the
    // others, for its owner, disabled if it was. `old` is destroyed, and
    // the dependencies to and from it are gone: declare them again, then
    // build_dependencies().
    SystemId replace_system(SystemId const& old, system sys);

    // Lays Game systems out in parallel layers. Can be called again after
    // systems were added or removed: it starts over from the explicit
    // depends_on() each time. `verbose` prints the layers.
    void build_dependencies(bool verbose = true);

    // Systems added from now on belong to `owner` ("" = nobody, the
    // engine's own), see registry::begin_owner.
    void set_owner(std::string owner);

    // The remove_* functions destroy the systems they match and drop them
    // from the other systems' dependencies. They return the systems'
    // former addresses, only good as keys now. Call build_dependencies()
    // before the next run (registry's unload_* functions do all of it). A
    // SystemId of a removed system dangles.

    // Every system added for `owner`.
    std::vector<ISystem const*> remove_systems_of(std::string const& owner);
    // Every system declaring `component` (in its BaseSystem Components<>).
    // Each one is named on stderr: this one is usually a side effect.
    std::vector<ISystem const*> remove_systems_using(std::type_index component);
    // Every system of type T (or derived from it).
    template<typename T>
    std::vector<ISystem const*> remove_systems_of_type();
    // That one system; nothing if it isn't (or no longer) registered.
    std::vector<ISystem const*> remove_system(SystemId const& id);

private:
    friend class SystemId;
    friend class SystemRunner;

    // What a system declares in its Components<>.
    struct ComponentAccess {
        std::unordered_set<std::type_index> reads;
        std::unordered_set<std::type_index> writes;

        bool uses(std::type_index component) const;
        // One of them writes what the other has: not at the same time.
        bool conflicts_with(ComponentAccess const& other) const;
    };

    struct SystemInfo {
        bool is_enabled = true;
        SystemCategory category = SystemCategory::Game;
        std::vector<ISystem*> depends_on; // previous
        std::vector<ISystem*> auto_depends_on;
        std::vector<ISystem*> relying;    // next
        ComponentAccess components;
        std::string owner;
    };

    // What every remove_* function does, for the systems `matches` picks.
    std::vector<ISystem const*> remove_systems_if(std::function<bool(ISystem*, SystemInfo const&)> const& matches);

    // --- internal operations used by SystemId ---
    void add_dependency(ISystem* self, ISystem* other);
    void set_enabled(ISystem* sys, bool enabled);
    bool is_system_enabled(ISystem* sys) const;

    void add_to_independant_pool(ISystem* sys);
    void remove_from_independant_pool(ISystem* sys);

    // --- Dependency component
    std::optional<std::size_t> try_place_in_layer(
        ISystem* sys,
        ComponentAccess const& comps,
        std::size_t min_layer,
        std::vector<std::vector<ISystem*>>& layers,
        std::vector<std::vector<ComponentAccess>>& element_comps) const;

    bool layer_has_conflict(
        ComponentAccess const& comps,
        std::vector<ComponentAccess> const& existing_at_layer) const;

    std::size_t assign_layer(
            ISystem* sys,
            std::unordered_map<ISystem*, std::size_t>& assigned,
            std::unordered_set<ISystem*>& visiting,
            std::vector<std::vector<ISystem*>>& layers,
            std::vector<std::vector<ComponentAccess>>& element_comps) const;

    void print_layers(std::vector<std::vector<ISystem*>> const& layers) const;
    void apply_layers_as_dependencies(std::vector<std::vector<ISystem*>> const& layers);
    void add_auto_dependency(ISystem* self, ISystem* other);

    bool consume_dirty();

    std::vector<ISystem*> _independant_elems;
    std::vector<system> _all_systems;
    std::unordered_map<ISystem*, SystemInfo> _system_info;
    std::string _owner;
    bool _dirty = true;
};

} // namespace ecs

#include "templates/SystemManager.tpp"
