#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"
#include "ISystem.hpp"
#include "ecs/SystemManager.hpp"
#include "ecs/SystemRunner.hpp"
#include <mutex>
#include <unordered_map>
#include <any>
#include <typeindex>
#include <set>
#include <functional>


namespace ecs {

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
        entity reserve_entity();
        entity entity_from_index(std::size_t idx);
        bool is_entity_valid(entity const &e) const;

        void delete_entity(entity const &e);

        template<typename Component, typename ...Params>
        Component &emplace_component(entity const &to, Params &&...p);

        template<typename Component>
        void remove_component(entity const &from);




        // Returns nullptr if the resource was never emplaced — check before use,
        // or go through SystemContext::resource() which wraps this in a
        // null-safe Resource<T> handle.
        template<typename Resource>
        Resource *resource();

        template<typename Resource>
        const Resource *resource() const;

        template<typename Resource, typename... Args>
        Resource& emplace_resource(Args&&...);

        template<typename Resource>
        bool has_resource() const;

        template<typename Resource>
        void remove_resource();

        SystemManager &systems();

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

        SystemManager _systems;
        SystemRunner _runner;
        // std::vector<std::unique_ptr<ISystem>> _systems;
};


}

#include "templates/Registry.tpp"
