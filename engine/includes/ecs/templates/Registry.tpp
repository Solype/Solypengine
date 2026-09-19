#pragma once

#include <stdexcept>

#include "../Registry.hpp"
#include "../SparseArray.hpp"

template <class Component>
sparse_array<Component> &ecs::registry::register_component()
{
    std::type_index type = typeid(Component);
    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        this->_components_arrays[type] = sparse_array<Component>();
        this->_destructors[type] = [&](registry &reg, entity const &e) {
            auto &array = reg.get_components<Component>();
            if (array.size() <= e) {
                return;
            }
            array.erase(e);
        };

    }
    return std::any_cast<sparse_array<Component>&>(this->_components_arrays[type]);
}

template <class Component>
sparse_array<Component>& ecs::registry::get_components()
{
    std::type_index type = typeid(Component);

    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        throw std::runtime_error("Cannot retrieve unregistered component");
    }
    std::any_cast<sparse_array<Component>&>(this->_components_arrays.at(type));
    return std::any_cast<sparse_array<Component>&>(this->_components_arrays.at(type));
}

template <class Component>
sparse_array<Component> const& ecs::registry::get_components() const
{
    std::type_index type = typeid(Component);
    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        return this->register_component<Component>();
    }
    return std::any_cast<sparse_array<Component> const&>(this->_components_arrays.at(type));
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





template<typename T, typename... Args>
T& ecs::registry::emplace_resource(Args&&... args)
{
    // A ResourceCell<T> owns a std::mutex, so it isn't CopyConstructible —
    // std::any requires that of whatever it stores, hence the indirection
    // through a shared_ptr (itself copyable) rather than storing the cell
    // directly.
    auto cell = std::make_shared<ecs::detail::ResourceCell<T>>(std::forward<Args>(args)...);
    T& ref = cell->value;

    _resources[typeid(T)] = std::move(cell);
    return ref;
}

template<typename T>
ecs::Resource<T> ecs::registry::resource()
{
    auto it = _resources.find(typeid(T));

    if (it == _resources.end())
        return ecs::Resource<T>(nullptr, nullptr);

    auto& cell = std::any_cast<std::shared_ptr<ecs::detail::ResourceCell<T>>&>(it->second);
    return ecs::Resource<T>(&cell->value, &cell->mutex);
}

template<typename T>
bool ecs::registry::has_resource() const
{
    return _resources.contains(typeid(T));
}

template<typename T>
void ecs::registry::remove_resource()
{
    _resources.erase(typeid(T));
}

template<typename T>
void ecs::registry::register_event()
{
    // Same shared_ptr indirection as emplace_resource, for the same
    // reason: ResourceCell<Event<T>> owns a mutex, so std::any can't hold
    // it directly.
    auto cell = std::make_shared<ecs::detail::ResourceCell<ecs::Event<T>>>();
    auto* raw = cell.get();

    _events[typeid(T)] = std::move(cell);
    _event_resetters.push_back([raw]() {
        std::lock_guard<std::recursive_mutex> lock(raw->mutex);
        raw->value.clear();
    });
}

template<typename T>
ecs::Resource<ecs::Event<T>> ecs::registry::event()
{
    auto it = _events.find(typeid(T));

    if (it == _events.end())
        return ecs::Resource<ecs::Event<T>>(nullptr, nullptr);

    auto& cell = std::any_cast<std::shared_ptr<ecs::detail::ResourceCell<ecs::Event<T>>>&>(it->second);
    return ecs::Resource<ecs::Event<T>>(&cell->value, &cell->mutex);
}
