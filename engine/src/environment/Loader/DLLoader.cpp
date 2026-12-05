/*
** EPITECH PROJECT, 2024
** arcade
** File description:
** DLLoader
*/

#include "environment/loader/DLLoader.hpp"
#ifdef _WIN32
    #include <filesystem>
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <dlfcn.h>
#endif

#ifdef _WIN32

void *DLLdr::detail::open_library(std::string const &filename)
{
    HMODULE lib = LoadLibraryA(filename.c_str());

    // Read before writing anything: writing to the console resets it.
    // 126: the library or one it links against wasn't found.
    if (lib == nullptr) {
        DWORD const error = GetLastError();
        std::cerr << filename << ": LoadLibrary error " << error << std::endl;
    }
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

void DLLdr::add_search_directory(std::string const &dir)
{
    // Absolute: a relative one would be resolved against whatever the
    // current directory is at each load.
    std::string const absolute = std::filesystem::absolute(dir).string();

    if (!SetDllDirectoryA(absolute.c_str())) {
        DWORD const error = GetLastError();
        std::cerr << absolute << ": SetDllDirectory error " << error << std::endl;
    }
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

void DLLdr::add_search_directory(std::string const &)
{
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
