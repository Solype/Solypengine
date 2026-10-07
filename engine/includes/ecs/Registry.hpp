#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"
#include "ISystem.hpp"
#include "Resource.hpp"
#include "Event.hpp"
#include "ecs/SystemManager.hpp"
#include "ecs/SystemRunner.hpp"
#include "ecs/SystemProfiler.hpp"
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
        entity entity_from_index(std::size_t idx);
        bool is_entity_valid(entity const &e) const;

        // Currently-alive entities: every id ever handed out, minus the
        // ones freed back onto the recycling list (see delete_entity) —
        // not the same as the highest id ever reached, which never goes
        // down as ids get reused.
        std::size_t alive_entity_count() const;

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

        // Runs all enabled Startup systems once, sequentially, on the
        // calling thread. Call once before the main loop starts.
        void run_startup_systems();

        // One frame is: run_input_systems() once, run_tick() zero or more
        // times (Core decides how many, see EngineState::fixed_delta_time),
        // then run_update_systems() and run_graphics_systems() once. Each
        // flushes its own Commands at the end, so what a tick creates or
        // deletes is there for the next tick.

        // Input systems, sequentially on the calling thread.
        void run_input_systems(float delta_time);
        // One simulation tick: Game systems (parallelized via the thread
        // pool), then Tick events are cleared.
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

        std::unordered_map<std::type_index, std::any> _resources;

        std::unordered_map<std::type_index, std::any> _events;
        std::vector<std::function<void()>> _tick_event_resetters;
        std::vector<std::function<void()>> _frame_event_resetters;

        // Clears every event queue of that scope. Only called between
        // phases — single-threaded at that point (Game has fully joined,
        // the other categories run sequentially on the calling thread),
        // so no system can be mid-access.
        static void reset_events(std::vector<std::function<void()>> const& resetters);

        // Runs one category (sequentially, or the parallel Game graph),
        // clears `resetters` if given, flushes the Commands, and records
        // the time under `phase`.
        void run_phase(SystemCategory category, float delta_time, SystemProfiler::Phase phase,
                       std::vector<std::function<void()>> const *resetters);

        SystemManager _systems;
        // Before _runner, which keeps a reference to it. Debug-only
        // timings, see SystemProfiler.
        SystemProfiler _profiler;
        SystemRunner _runner;
        // std::vector<std::unique_ptr<ISystem>> _systems;
};


}

#include "templates/Registry.tpp"
