#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"
#include "ISystem.hpp"
#include "Resource.hpp"
#include "Event.hpp"
#include "ecs/SystemManager.hpp"
#include "ecs/SystemRunner.hpp"
#include "ecs/ThreadPool/ThreadPool.hpp"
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
        // Unlike a plain resource, an event queue is reset automatically —
        // see reset_events() — so producers never manage their own clear.
        template<typename T>
        void register_event();

        // Returns a handle whose is_valid() is false if the event type
        // was never registered. Same locked operator-> access as
        // resource<T>(): send()/read()/replace() on the ecs::Event<T>
        // each take the lock for one call.
        template<typename T>
        Resource<Event<T>> event();

        SystemManager &systems();

        // The pool ecs::Command::foreach() dispatches per-entity tasks to.
        // Deliberately separate from SystemRunner's own pool: foreach()
        // blocks its calling thread until its tasks finish, and that
        // calling thread is often itself a SystemRunner worker running the
        // system that called foreach() — waiting on the *same* pool it's
        // already occupying a thread of could deadlock every worker at
        // once with nothing left to pick the pending tasks up.
        threadpool::ThreadPool &foreach_pool();

        // Runs all enabled Startup systems once, sequentially, on the
        // calling thread. Call once before the main loop starts.
        void run_startup_systems();

        // Runs all enabled Game systems (parallelized via the thread pool),
        // then all enabled Graphics systems sequentially on the calling
        // thread (rendering backends are bound to a single thread).
        void run_systems(float delta_time);

        // Runs all enabled Shutdown systems once, sequentially, on the
        // calling thread. Call once after the main loop has stopped.
        void run_shutdown_systems();

    private :

        std::unordered_map<std::type_index, std::any> _components_arrays;

        using destructor_t = std::function<void(registry &, entity const &)>;
        std::unordered_map<std::type_index, destructor_t> _destructors;

        std::mutex _entity_stack_mutex;
        std::set<entity> _unused_entities;
        std::size_t _total_entity_count = 0;

        std::unordered_map<std::type_index, std::any> _resources;

        std::unordered_map<std::type_index, std::any> _events;
        std::vector<std::function<void()>> _event_resetters;

        // Clears every registered event queue. Called once by
        // run_systems(), after Graphics — single-threaded at that point
        // (Game has fully joined, Graphics runs sequentially on the
        // calling thread), so no system can be mid-access.
        void reset_events();

        SystemManager _systems;
        SystemRunner _runner;
        threadpool::ThreadPool _foreach_pool;
        // std::vector<std::unique_ptr<ISystem>> _systems;
};


}

#include "templates/Registry.tpp"
