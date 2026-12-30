#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"
#include "ISystem.hpp"
#include "Resource.hpp"
#include "Event.hpp"
#include "ecs/ComponentInfo.hpp"
#include "ecs/SystemManager.hpp"
#include "ecs/SystemRunner.hpp"
#include "ecs/SystemProfiler.hpp"
#include "ecs/ThreadPool/ThreadPool.hpp"
#include "ecs/TypeId.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <any>
#include <typeindex>
#include <set>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>


namespace ecs {

namespace detail {

// Backing storage for a resource: the value plus the mutex that
// Resource<T>::operator-> locks for the duration of each access. Lives
// behind std::any in registry::_resources, one per resource type.
template<typename T>
struct ResourceCell {
    T value;
    mutable std::recursive_mutex mutex;

    template<typename... Args>
    explicit ResourceCell(Args&&... args) : value(std::forward<Args>(args)...) {}
};

}

class registry {
    public :
        registry();

        template <class Component>
        sparse_array<Component> &register_component();

        // Lists the fields of a component type (registered if it wasn't),
        // for tools that show or edit components without knowing their
        // types: see ComponentDescription. Optional, and starts the list
        // over if it was already described. Call it from the library that
        // registers the component: the description goes when it does.
        template <class Component>
        ComponentDescription<Component> describe_component();

        // Every registered component type, in registration order. The
        // pointers are good until that type is unregistered.
        std::vector<ComponentInfo const *> component_infos() const;

        template <class Component>
        sparse_array<Component> &get_components();

        template <class Component>
        sparse_array<Component> const &get_components() const;

        entity create_entity();

        // Creates an entity and immediately emplaces each argument as a
        // component on it (one per type in the pack). Unlike
        // Command::create_entity, this is synchronous — for setup code
        // that already has direct registry access (GameInterface::on_init,
        // Startup systems), not for use mid-frame from inside a Game
        // system's execute() (use Command there instead).
        template<typename... Components>
        entity create_entity(Components&&... comps);

        entity reserve_entity();
        // The handle of index idx at its current generation (an index read
        // from a component array, an id kept by physics or a scene).
        entity entity_from_index(std::size_t idx) const;
        // Generation of every id (see entity_at); for queries.
        std::vector<std::uint32_t> const &generations() const { return _generations; }
        // Alive, and the same generation: false for a handle kept past its
        // entity's deletion, even once the index is reused.
        bool is_entity_valid(entity const &e) const;

        // Currently-alive entities: every id ever handed out, minus the
        // ones freed back onto the recycling list (see delete_entity) —
        // not the same as the highest id ever reached, which never goes
        // down as ids get reused.
        std::size_t alive_entity_count() const;

        // One past the highest id ever handed out: with is_entity_valid,
        // walks every alive entity.
        std::size_t entity_id_limit() const;

        // No-op on a handle that is no longer valid (deleted, or stale).
        void delete_entity(entity const &e);

        template<typename Component, typename ...Params>
        Component &emplace_component(entity const &to, Params &&...p);

        template<typename Component>
        void remove_component(entity const &from);




        // Returns a handle whose is_valid() is false if the resource was
        // never emplaced — check before use. All access goes through the
        // handle's operator->, which locks the resource's own mutex for
        // the duration of each call (see ecs::Resource<T>).
        template<typename T>
        Resource<T> resource();

        // Unguarded: only meant for one-time setup (Core::register_native_
        // resources, GameInterface::on_init), always single-threaded and
        // before any system runs. Returns the raw value, not a locked
        // handle — don't use this once systems may be running concurrently.
        template<typename T, typename... Args>
        T& emplace_resource(Args&&...);

        template<typename T>
        bool has_resource() const;

        template<typename T>
        void remove_resource();

        // --- Events --- //
        // Registers an event payload type once, before any system runs
        // (mirrors emplace_resource, same single-threaded-setup caveat).
        // Unlike a plain resource, an event queue is reset automatically,
        // so producers never manage their own clear. When depends on
        // `scope`: a Tick event (the default — physics contacts, gameplay
        // events) is cleared after every tick, so each tick only sees its
        // own; a Frame event (raw input) is cleared once per frame, after
        // Graphics, and is meant for the per-frame categories (Input,
        // Update, Graphics) — a Game system reading one would see it on
        // every tick of the frame, or not at all on a frame with no tick.
        template<typename T>
        void register_event(EventScope scope = EventScope::Tick);

        // Returns a handle whose is_valid() is false if the event type
        // was never registered. Same locked operator-> access as
        // resource<T>(): send()/read()/replace() on the ecs::Event<T>
        // each take the lock for one call.
        template<typename T>
        Resource<Event<T>> event();

        SystemManager &systems();

        // work(0) to work(shares - 1), here and on threads of its own, started
        // at the first call: each takes the next one when it is done with its
        // last. Back once all are done. Not on the threads of the systems: one
        // that waits there for its shares would keep the thread they need. For
        // SystemContext::foreach.
        void share(std::size_t shares, std::function<void(std::size_t)> const &work);
        static constexpr std::size_t kForeachThreads = 4;

        // Runs all enabled Startup systems once, sequentially, on the
        // calling thread. Call once before the main loop starts.
        void run_startup_systems();
        // Only `owner`'s (see begin_owner): for a plugin or game loaded
        // once the main loop has started.
        void run_startup_systems(std::string const& owner);

        // One frame is: run_input_systems() once, run_tick() zero or more
        // times (Core decides how many, see EngineState::fixed_delta_time),
        // then run_update_systems() and run_graphics_systems() once. Each
        // flushes its own Commands at the end, so what a tick creates or
        // deletes is there for the next tick.

        // Input systems, sequentially on the calling thread.
        void run_input_systems(float delta_time);
        // One simulation tick: PreTick systems, sequentially on the calling
        // thread, then Game systems (parallelized via the thread pool),
        // then Tick events are cleared.
        void run_tick(float delta_time);
        // Update systems, sequentially on the calling thread.
        void run_update_systems(float delta_time);
        // Graphics systems, sequentially on the calling thread (rendering
        // backends are bound to a single thread), then Frame events are
        // cleared. Ends the frame.
        void run_graphics_systems(float delta_time);

        // A whole frame with exactly one tick of `delta_time` — for tests
        // and anything that doesn't need a fixed step.
        void run_systems(float delta_time);

        // Runs all enabled Shutdown systems once, sequentially, on the
        // calling thread. Call once after the main loop has stopped.
        void run_shutdown_systems();

        // --- Unloading --- //
        // Everything registered between begin_owner(name) and end_owner() —
        // the component types and event types it creates, the resources it
        // emplaces, the systems it adds — is recorded as `name`'s. Core
        // wraps each plugin's and the game's on_init in it. Outside of
        // that (the engine's own registrations), nothing is recorded.
        void begin_owner(std::string name);
        void end_owner();

        // Removes all of `owner`'s systems, events, resources and component
        // types (as unload_component does: with every entity's component of
        // those types and every other system declaring them; the entities
        // themselves stay), then lays the remaining systems out again.
        // Between frames only, and while the owner's library is still
        // loaded: this runs its destructors.
        void unload_owner(std::string const& owner);

        // A single feature no longer needed. Same rules as unload_owner:
        // between frames (from a system, go through Command's
        // unload_system/unload_component), library still loaded.

        // Removes every system of type T (or derived from it). Returns how
        // many there were.
        template<typename T>
        std::size_t unload_system();
        // Removes that one system; false if it isn't registered.
        bool unload_system(SystemManager::SystemId const& id);
        // SystemManager::replace_system, same rules: build_dependencies()
        // is still to be called.
        SystemManager::SystemId replace_system(SystemManager::SystemId const& old, std::unique_ptr<ISystem> sys);

        // Unregisters component type T: every entity's T goes, and so do
        // the systems declaring T in their Components<> (they couldn't
        // query it anymore; each is named on stderr). No-op if T isn't
        // registered. register_component<T>() brings it back, empty.
        template<typename Component>
        void unload_component();

        // Deletes every alive entity (with all its components).
        void delete_all_entities();

    private :

        // The maps own each component array / resource / event queue; the
        // *_slots vectors are how they're found: indexed by
        // detail::type_id<T>(), null when that type was never registered.
        // Written only by registration (single-threaded setup), read by
        // every lookup — a vector index instead of hashing a type name.
        std::unordered_map<std::type_index, std::any> _components_arrays;
        std::vector<void *> _component_slots;
        std::vector<void *> _resource_slots;
        std::vector<void *> _event_slots;

        static void set_slot(std::vector<void *> &slots, std::size_t id, void *value);
        static void *find_slot(std::vector<void *> const& slots, std::size_t id)
        {
            return id < slots.size() ? slots[id] : nullptr;
        }

        using destructor_t = std::function<void(registry &, entity const &)>;
        std::unordered_map<std::type_index, destructor_t> _destructors;

        // In registration order. Behind pointers: ComponentDescription and
        // component_infos() hand out addresses.
        std::vector<std::unique_ptr<ComponentInfo>> _component_infos;

        // Guards entity allocation: Command::create_entity reserves ids
        // from Game systems running in parallel.
        std::mutex _entity_stack_mutex;
        // Free ids, lowest reused first.
        std::set<entity> _unused_entities;
        // Ids ever handed out — read without the lock by is_entity_valid.
        std::atomic<std::size_t> _total_entity_count = 0;
        // One byte per id up to its size(): 1 while free. Only resized by
        // delete_entity (Command flush or setup, single-threaded); ids
        // minted after that are past its end and never freed yet. Bytes
        // are flipped through std::atomic_ref, since a reserve mid-frame
        // can recycle an id another thread is checking.
        std::vector<std::uint8_t> _is_free;
        // Generation of each id up to its size(), bumped by delete_entity;
        // resized only there, like _is_free (ids past its end: 0).
        std::vector<std::uint32_t> _generations;

        std::unordered_map<std::type_index, std::any> _resources;

        using resetters_t = std::unordered_map<std::type_index, std::function<void()>>;
        std::unordered_map<std::type_index, std::any> _events;
        resetters_t _tick_event_resetters;
        resetters_t _frame_event_resetters;

        // Clears every event queue of that scope. Only called between
        // phases — single-threaded at that point (Game has fully joined,
        // the other categories run sequentially on the calling thread),
        // so no system can be mid-access.
        static void reset_events(resetters_t const& resetters);

        // Runs one category (sequentially, or the parallel Game graph),
        // clears `resetters` if given, flushes the Commands, and records
        // the time under `phase`.
        void run_phase(SystemCategory category, float delta_time, SystemProfiler::Phase phase,
                       resetters_t const *resetters);

        // What each owner registered (see begin_owner): the type and its
        // slot index (detail::type_id) for each kind.
        struct OwnedType {
            std::type_index type;
            std::size_t slot;
        };
        struct Owned {
            std::vector<OwnedType> components;
            std::vector<OwnedType> resources;
            std::vector<OwnedType> events;
        };
        std::unordered_map<std::string, Owned> _owned;
        std::string _owner;

        // Records `type` as the current owner's (no-op without one). A
        // resource can be emplaced again by someone else: the last one
        // owns it.
        void record_owned(std::vector<OwnedType> Owned::*kind, std::type_index type, std::size_t slot);

        // Unregisters a component type, and removes the systems declaring
        // it (returned, as SystemManager::remove_* does). Doesn't lay the
        // systems out again: see systems_removed.
        std::vector<ISystem const*> remove_component_type(std::type_index type, std::size_t slot);
        // After systems were removed: drops their profiler stats and lays
        // the remaining ones out again. No-op if `removed` is empty.
        void systems_removed(std::vector<ISystem const*> const& removed);

        SystemManager _systems;
        // Before _runner, which keeps a reference to it. Debug-only
        // timings, see SystemProfiler.
        SystemProfiler _profiler;
        SystemRunner _runner;
        std::once_flag _foreach_started;
        threadpool::ThreadPool _foreach_pool;
        // std::vector<std::unique_ptr<ISystem>> _systems;
};


}

#include "templates/Registry.tpp"
