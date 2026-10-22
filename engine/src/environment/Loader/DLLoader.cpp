/*
** EPITECH PROJECT, 2024
** arcade
** File description:
** DLLoader
*/

#include "environment/loader/DLLoader.hpp"
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <dlfcn.h>
#endif

#ifdef _WIN32

void *DLLdr::detail::open_library(std::string const &filename)
{
    HMODULE lib = LoadLibraryA(filename.c_str());

    if (lib == nullptr)
        std::cerr << filename << ": LoadLibrary error " << GetLastError() << std::endl;
    return reinterpret_cast<void *>(lib);
}

void DLLdr::detail::close_library(void *lib)
{
    FreeLibrary(reinterpret_cast<HMODULE>(lib));
}

void *DLLdr::detail::find_symbol(void *lib, std::string const &name)
{
    return reinterpret_cast<void *>(GetProcAddress(reinterpret_cast<HMODULE>(lib), name.c_str()));
}

#else

void *DLLdr::detail::open_library(std::string const &filename)
{
    void *lib = dlopen(filename.c_str(), RTLD_LAZY);

    if (lib == nullptr)
        std::cerr << dlerror() << std::endl;
    return lib;
}

void DLLdr::detail::close_library(void *lib)
{
    dlclose(lib);
}

void *DLLdr::detail::find_symbol(void *lib, std::string const &name)
{
    return dlsym(lib, name.c_str());
}

#endif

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
