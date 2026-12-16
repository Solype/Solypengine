#pragma once

#include "ecs/ComponentInfo.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemManager.hpp"
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// What a library (the game, a plugin) declares with the macros of
// ecs/Declare.hpp. Each library has a list of its own, filled as it's
// opened: Core reads it through solypengine_declarations(), registers the
// components before on_init and adds the systems after it.
//
// Hidden: a library must never end up with another one's copy of this code
// or of its list, which would go when that other one is unloaded. Windows
// libraries keep theirs to themselves already.
#if defined(_WIN32)
    #define SOLYPENGINE_HIDDEN
#else
    #define SOLYPENGINE_HIDDEN [[gnu::visibility("hidden")]]
#endif

namespace ecs {

class registry;

namespace detail {

// T's name as readable_type_name gives it, without its typeid: that one is
// with the system's code, which may be in another library.
template<typename T>
constexpr char const *type_signature()
{
#if defined(__GNUC__)
    return __PRETTY_FUNCTION__;
#else
    return __FUNCSIG__;
#endif
}

std::string type_name_in(std::string signature);

template<typename T>
std::string type_name()
{
    return type_name_in(type_signature<T>());
}

}

// What a SYSTEM says of itself, in an optional
// `static void setup(ecs::SystemSetup& setup)`.
class SystemSetup {
public:
    // Runs after (before) the system of type T, the engine's, a plugin's or
    // the library's own. Game systems only: the other categories run one by
    // one in the order they were added.
    template<typename T>
    SystemSetup& after()
    {
        _orders.push_back({ detail::type_name<T>(), true });
        return *this;
    }

    template<typename T>
    SystemSetup& before()
    {
        _orders.push_back({ detail::type_name<T>(), false });
        return *this;
    }

    // Added only if `condition` holds once on_init is done (on the server
    // only, say).
    SystemSetup& only_if(std::function<bool(registry&)> condition)
    {
        _conditions.push_back(std::move(condition));
        return *this;
    }

private:
    friend class Declarations;

    struct Order {
        std::string other;
        bool after;
    };

    std::vector<Order> _orders;
    std::vector<std::function<bool(registry&)>> _conditions;
};

class Declarations {
public:
    struct Component {
        std::string (*name)();
        // Does nothing if the type is registered and described already: a
        // header of another library, included here, declares it here too.
        void (*apply)(registry&);
    };

    struct System {
        std::string (*name)();
        void (*setup)(SystemSetup&);
        std::unique_ptr<ISystem> (*make)();
    };

    std::vector<Component> components;
    std::vector<System> systems;

    // Both in the order of the names: that of the files in the library
    // isn't to be relied on. A system already there isn't added again.
    void register_components(registry& reg) const;
    void add_systems(registry& reg) const;

    // `system`, rebuilt, instead of the one of the same name: removed if
    // its conditions don't hold anymore, added if it wasn't there. The
    // orders `systems` declare are applied again; its state starts over.
    // false, without the system, if they make a cycle. Between frames only,
    // and the owner set (registry::begin_owner).
    bool replace_system(registry& reg, System const& system) const;

private:
    static SystemSetup setup_of(System const& system);
    static bool is_wanted(registry& reg, SystemSetup const& setup);
    static void order(registry& reg, System const& system, SystemSetup const& setup, bool report);
};

namespace detail {

// This library's.
SOLYPENGINE_HIDDEN inline Declarations& declarations()
{
    static Declarations list;
    return list;
}

}

}

// How Core finds a library's list. Emitted in every library including this,
// as GameInterface.hpp and PluginInterface.hpp do.
extern "C" [[gnu::used]] inline ecs::Declarations const *solypengine_declarations()
{
    return &ecs::detail::declarations();
}
