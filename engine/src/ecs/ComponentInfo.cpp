#include "ecs/ComponentInfo.hpp"
#include <cstdlib>
#include <cxxabi.h>
#include <memory>

std::string ecs::ComponentInfo::short_name() const
{
    // Not a template argument's "::" (Wrapper<ns::T>).
    std::size_t const end = name.find('<');
    std::size_t const separator = name.rfind("::", end);
    return separator == std::string::npos ? name : name.substr(separator + 2);
}

std::string ecs::detail::readable_type_name(std::type_index type)
{
    return readable_type_name(type.name());
}

std::string ecs::detail::readable_type_name(char const *mangled)
{
    int status = 0;
    std::unique_ptr<char, void (*)(void *)> const readable(
        abi::__cxa_demangle(mangled, nullptr, nullptr, &status), std::free);
    return status == 0 && readable ? readable.get() : mangled;
}
