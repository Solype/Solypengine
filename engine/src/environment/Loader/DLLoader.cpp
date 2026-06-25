/*
** EPITECH PROJECT, 2024
** arcade
** File description:
** DLLoader
*/

#include "private/environment/loader/DLLoader.hpp"
#include <dlfcn.h>
#include <functional>

DLLdr::DLLoaderException::DLLoaderException(DLLdr::DLLoaderExcepId id) :
m_id(id)
{}

const char *DLLdr::DLLoaderException::what(void) const noexcept
{
    if (m_id == LibNotOpened)
        return "lib not opened";

    if (m_id == SymNotFound)
        return "symbol not found";

    if (m_id == SymTypeMismatch)
        return "symbol type mismatch";
    return "unknown error";
}

template<typename T>
DLLdr::DLLoader<T>::DLLoader() : m_lib(nullptr)
{}

template<typename T>
DLLdr::DLLoader<T>::~DLLoader()
{
    close();
}
