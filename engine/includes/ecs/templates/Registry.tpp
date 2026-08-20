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
            auto& optional_component = array[e];
            if (optional_component.has_value()) {
                optional_component.reset();
            }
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

template<typename Component>
void ecs::registry::remove_component(entity const &from)
{
    auto &type = typeid(Component);
    auto &destructor = this->_destructors.at(type);
    destructor(*this, from);
}





template<typename Resource, typename... Args>
Resource& ecs::registry::emplace_resource(Args&&... args)
{
    auto& any = _resources[typeid(Resource)];

    any.emplace<Resource>(std::forward<Args>(args)...);

    return *std::any_cast<Resource>(&any);
}


template<typename Resource>
Resource &ecs::registry::resource()
{
    auto it = _resources.find(typeid(Resource));

    if (it == _resources.end())
        return nullptr;

    return std::any_cast<Resource>(&it->second);
}

template<typename Resource>
const Resource &ecs::registry::resource() const
{
    auto it = _resources.find(typeid(Resource));

    if (it == _resources.end())
        return nullptr;

    return std::any_cast<Resource>(&it->second);
}

template<typename Resource>
bool ecs::registry::has_resource() const
{
    return _resources.contains(typeid(Resource));
}

template<typename Resource>
void ecs::registry::remove_resource()
{
    _resources.erase(typeid(Resource));
}
