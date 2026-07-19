#pragma once

#include "Registry.hpp"
#include "SparseArray.hpp"

template <class Component>
ecs::sparse_array<Component> &ecs::registry::register_component()
{
    std::type_index type = typeid(Component);
    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        this->_components_arrays[type] = ecs::sparse_array<Component>();
        this->_destructors[type] = [&](registry &reg, entity const &e) {
            auto &array = reg.get_components<Component>();
            if (array.size() <= e) {
                return;
            }
            if (auto& optional_component = array[e]; optional_component.has_value()) {
                optional_component.reset();
            }
        };

    }
    return std::any_cast<sparse_array<Component>&>(this->_components_arrays[type]);
}

template <class Component>
ecs::sparse_array<Component>& ecs::registry::get_components()
{
    std::type_index type = typeid(Component);

    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        return this->register_component<Component>();
    }
    std::any_cast<sparse_array<Component>&>(this->_components_arrays.at(type));
    return std::any_cast<sparse_array<Component>&>(this->_components_arrays.at(type));
}

template <class Component>
ecs::sparse_array<Component> const& ecs::registry::get_components() const
{
    std::type_index type = typeid(Component);
    if (this->_components_arrays.find(type) == this->_components_arrays.end()) {
        std::string error("Component not registered in registry ");
        throw std::runtime_error(error + type.name());
    }
    return std::any_cast<sparse_array<Component> const&>(this->_components_arrays.at(type));
}

template<typename Component, typename ...Params >
Component &ecs::registry::emplace_component(entity const &to, Params &&...p)
{
    ecs::sparse_array<Component> &components = this->get_components<Component>();
    return components.emplace_at(to, std::forward<Params>(p)...);
}

template<typename Component>
void ecs::registry::remove_component(entity const &from)
{
    auto &type = typeid(Component);
    auto &destructor = this->_destructors.at(type);
    destructor(*this, from);
}

