#pragma once

#include <algorithm>
#include <stdexcept>

#include "../Registry.hpp"
#include "../SparseArray.hpp"

template <class Component>
sparse_array<Component> &ecs::registry::register_component()
{
    std::type_index type = typeid(Component);
    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        this->_components_arrays[type] = sparse_array<Component>();
        // std::any keeps a value this big on the heap, and map nodes never
        // move: the pointer stays valid for the registry's lifetime.
        set_slot(_component_slots, detail::type_id<Component>(),
            &std::any_cast<sparse_array<Component>&>(this->_components_arrays[type]));
        this->_destructors[type] = [&](registry &reg, entity const &e) {
            auto &array = reg.get_components<Component>();
            if (array.size() <= e) {
                return;
            }
            array.erase(e);
        };
        auto info = std::make_unique<ComponentInfo>(ComponentInfo{ .type = type, .name = detail::readable_type_name(type) });
        info->find = [](registry &reg, entity const &e) -> void * {
            auto &array = reg.get_components<Component>();
            return array.contains(e) ? &*array[e] : nullptr;
        };
        if constexpr (std::is_default_constructible_v<Component>)
            info->add = [](registry &reg, entity const &e) { reg.emplace_component<Component>(e); };
        info->remove = [](registry &reg, entity const &e) { reg.remove_component<Component>(e); };
        _component_infos.push_back(std::move(info));
        record_owned(&Owned::components, type, detail::type_id<Component>());
    }
    return std::any_cast<sparse_array<Component>&>(this->_components_arrays[type]);
}

template <class Component>
ecs::ComponentDescription<Component> ecs::registry::describe_component()
{
    register_component<Component>();
    auto const info = std::find_if(_component_infos.begin(), _component_infos.end(),
        [](auto const &known) { return known->type == typeid(Component); });
    return ComponentDescription<Component>(**info);
}

template <class Component>
sparse_array<Component>& ecs::registry::get_components()
{
    void *array = find_slot(_component_slots, detail::type_id<Component>());
    if (!array)
        throw std::runtime_error("Cannot retrieve unregistered component");
    return *static_cast<sparse_array<Component> *>(array);
}

template <class Component>
sparse_array<Component> const& ecs::registry::get_components() const
{
    void *array = find_slot(_component_slots, detail::type_id<Component>());
    if (!array)
        throw std::runtime_error("Cannot retrieve unregistered component");
    return *static_cast<sparse_array<Component> const *>(array);
}

template<typename Component, typename ...Params >
Component &ecs::registry::emplace_component(entity const &to, Params &&...p)
{
    sparse_array<Component> &components = this->get_components<Component>();
    return components.emplace_at(to, std::forward<Params>(p)...);
}

template<typename... Components>
ecs::entity ecs::registry::create_entity(Components&&... comps)
{
    entity e = this->create_entity();
    (this->emplace_component<std::decay_t<Components>>(e, std::forward<Components>(comps)), ...);
    return e;
}

template<typename Component>
void ecs::registry::remove_component(entity const &from)
{
    auto &type = typeid(Component);
    auto &destructor = this->_destructors.at(type);
    destructor(*this, from);
}





template<typename T>
std::size_t ecs::registry::unload_system()
{
    auto const removed = _systems.remove_systems_of_type<T>();
    systems_removed(removed);
    return removed.size();
}

template<typename Component>
void ecs::registry::unload_component()
{
    if (!find_slot(_component_slots, detail::type_id<Component>()))
        return;
    systems_removed(remove_component_type(typeid(Component), detail::type_id<Component>()));
}

template<typename T, typename... Args>
T& ecs::registry::emplace_resource(Args&&... args)
{
    // A ResourceCell<T> owns a std::mutex, so it isn't CopyConstructible —
    // std::any requires that of whatever it stores, hence the indirection
    // through a shared_ptr (itself copyable) rather than storing the cell
    // directly.
    auto cell = std::make_shared<ecs::detail::ResourceCell<T>>(std::forward<Args>(args)...);
    T& ref = cell->value;

    set_slot(_resource_slots, detail::type_id<T>(), cell.get());
    _resources[typeid(T)] = std::move(cell);
    record_owned(&Owned::resources, typeid(T), detail::type_id<T>());
    return ref;
}

template<typename T>
ecs::Resource<T> ecs::registry::resource()
{
    auto *cell = static_cast<ecs::detail::ResourceCell<T> *>(find_slot(_resource_slots, detail::type_id<T>()));
    if (!cell)
        return ecs::Resource<T>(nullptr, nullptr);
    return ecs::Resource<T>(&cell->value, &cell->mutex);
}

template<typename T>
bool ecs::registry::has_resource() const
{
    return find_slot(_resource_slots, detail::type_id<T>()) != nullptr;
}

template<typename T>
void ecs::registry::remove_resource()
{
    set_slot(_resource_slots, detail::type_id<T>(), nullptr);
    _resources.erase(typeid(T));
}

template<typename T>
void ecs::registry::register_event(EventScope scope)
{
    // Same shared_ptr indirection as emplace_resource, for the same
    // reason: ResourceCell<Event<T>> owns a mutex, so std::any can't hold
    // it directly.
    auto cell = std::make_shared<ecs::detail::ResourceCell<ecs::Event<T>>>();
    auto* raw = cell.get();

    set_slot(_event_slots, detail::type_id<T>(), raw);
    _events[typeid(T)] = std::move(cell);
    auto &resetters = scope == EventScope::Tick ? _tick_event_resetters : _frame_event_resetters;
    resetters[typeid(T)] = [raw]() {
        std::lock_guard<std::recursive_mutex> lock(raw->mutex);
        raw->value.clear();
    };
    record_owned(&Owned::events, typeid(T), detail::type_id<T>());
}

template<typename T>
ecs::Resource<ecs::Event<T>> ecs::registry::event()
{
    auto *cell = static_cast<ecs::detail::ResourceCell<ecs::Event<T>> *>(find_slot(_event_slots, detail::type_id<T>()));
    if (!cell)
        return ecs::Resource<ecs::Event<T>>(nullptr, nullptr);
    return ecs::Resource<ecs::Event<T>>(&cell->value, &cell->mutex);
}
