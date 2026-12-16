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

#include <deque>
#include <utility>

// The system's calls, below.
static void *open_file(std::string const &filename, bool complete);
static void close_file(void *lib);
static void *find_in_file(void *lib, std::string const &name);

namespace {

struct Builtin {
    std::string file;
    std::map<std::string, void *> symbols;
};

// In a function: filled by another file's static. A deque: the entries'
// addresses are the handles.
std::deque<Builtin> &builtins()
{
    static std::deque<Builtin> all;
    return all;
}

Builtin *builtin_of(void *lib)
{
    for (auto &builtin : builtins())
        if (&builtin == lib)
            return &builtin;
    return nullptr;
}

}

void DLLdr::add_builtin(std::string file, std::map<std::string, void *> symbols)
{
    builtins().push_back({ std::move(file), std::move(symbols) });
}

bool DLLdr::has_builtin()
{
    return !builtins().empty();
}

std::vector<std::string> DLLdr::builtin_in(std::string const &dir)
{
    std::vector<std::string> names;
    for (auto const &builtin : builtins())
        if (builtin.file.starts_with(dir + "/"))
            names.push_back(builtin.file.substr(dir.size() + 1));
    return names;
}

void *DLLdr::detail::open_library(std::string const &filename, bool complete)
{
    for (auto &builtin : builtins())
        if (builtin.file == filename)
            return &builtin;
    return open_file(filename, complete);
}

void DLLdr::detail::close_library(void *lib)
{
    if (!builtin_of(lib))
        close_file(lib);
}

void *DLLdr::detail::find_symbol(void *lib, std::string const &name)
{
    Builtin const *builtin = builtin_of(lib);
    if (!builtin)
        return find_in_file(lib, name);
    auto const found = builtin->symbols.find(name);
    return found == builtin->symbols.end() ? nullptr : found->second;
}

#ifdef _WIN32

static void *open_file(std::string const &filename, bool)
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

static void close_file(void *lib)
{
    FreeLibrary(reinterpret_cast<HMODULE>(lib));
}

static void *find_in_file(void *lib, std::string const &name)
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

static void *open_file(std::string const &filename, bool complete)
{
    void *lib = dlopen(filename.c_str(), complete ? RTLD_NOW : RTLD_LAZY);

    if (lib == nullptr)
        std::cerr << dlerror() << std::endl;
    return lib;
}

static void close_file(void *lib)
{
    dlclose(lib);
}

static void *find_in_file(void *lib, std::string const &name)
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
