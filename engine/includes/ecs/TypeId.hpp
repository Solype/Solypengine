#pragma once

#include <cstddef>
#include <typeindex>
#include <typeinfo>

namespace ecs::detail {

// A small dense integer per type (0, 1, 2...), so the registry can find a
// component array, resource or event queue by plain vector index instead
// of hashing the type's name on every lookup.
//
// Ids are handed out by one table that lives in the engine executable,
// keyed by std::type_index: a game or renderer plugin that ends up with
// its own copy of type_id<T>()'s static still gets the same id as the
// engine for the same type.
std::size_t type_id_of(std::type_index type);

template<typename T>
std::size_t type_id()
{
    static std::size_t const id = type_id_of(typeid(T));
    return id;
}

}
