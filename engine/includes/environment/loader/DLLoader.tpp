/*
** EPITECH PROJECT, 2024
** arcade
** File description:
** DLLoader
*/

#include "DLLoader.hpp"
#include <functional>

template<typename T>
DLLdr::DLLoader<T>::DLLoader() : m_lib(nullptr)
{}

template<typename T>
DLLdr::DLLoader<T>::~DLLoader()
{
    close();
}

template<typename T>
void DLLdr::DLLoader<T>::close(void)
{
    if (m_lib != nullptr) {
        detail::close_library(m_lib);
        m_lib = nullptr;
    }
}

template<typename T>
void DLLdr::DLLoader<T>::open(const std::string &filename)
{
    close();
    m_lib = detail::open_library(filename);
    if (m_lib == NULL) {
        throw DLLdr::DLLoaderException(DLLdr::LibNotOpened);
    }
}

template<typename T>
void *DLLdr::DLLoader<T>::find(std::string const &name) const
{
    return detail::find_symbol(m_lib, name);
}

template<typename T>
std::unique_ptr<T> DLLdr::DLLoader<T>::getSym(std::string const &name)
{
    void *sym = detail::find_symbol(m_lib, name);

    if (sym == nullptr) {
        throw DLLdr::DLLoaderException(DLLdr::SymNotFound);
    }

    std::function<std::unique_ptr<T>()> entryPoint = reinterpret_cast<std::unique_ptr<T>(*)()>(sym);
    std::unique_ptr<T> ptr = entryPoint();
    return ptr;
}
