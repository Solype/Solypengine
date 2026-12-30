#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Declarations.hpp"
#include "ecs/Registry.hpp"
#include <algorithm>
#include <memory>
#include <string_view>
#include <type_traits>
#include <vector>

// Components and systems that register themselves: nothing to add to
// on_init, nor to a list of descriptions.
//
//   COMPONENT(Gun) {
//       FIELD(float, cooldown, 0.2f, range(0.0f, 10.0f).step(0.01f))
//       FIELD(int, ammo, 30)
//       ENUM_FIELD(Mode, mode, Mode::Single, "Single", "Burst")
//       bool empty() const { return ammo == 0; }
//   };
//
//   SYSTEM(GunSystem, ecs::Components<ecs::RdComp<Gun>, ecs::RWComp<>>, ecs::Resources<Stats>) {
//       static void setup(ecs::SystemSetup& setup) { setup.after<PhysicsSystem3D>(); }
//       void execute(float dt, Accessor sys, ecs::Command& command) override;
//   };
//
// Both at namespace scope, in a header or not. They stay plain structs:
//
// - COMPONENT: members declared without FIELD work, but tools and scene
//   files don't know them. It has a base (empty), so `Gun{ .ammo = 3 }`
//   makes one, not `Gun{ 0.2f, 3 }`. What FIELD can't say goes in a
//   `static void describe(ecs::ComponentDescription<Gun>& description)`,
//   called after the fields (property(), read_only()...).
// - FIELD(type, name, value, options): the options are the calls that
//   follow ComponentDescription::field. A macro splits on commas, except in
//   (): write glm::vec3(1, 2, 3) rather than {1, 2, 3}, and name a type with
//   a comma in it with `using` first.
// - SYSTEM: its arguments are BaseSystem's. It's made with no argument: one
//   that needs some is still a class added in on_init. Included in a
//   library, its header declares it there, so its code must be linked in.
//   In its own src/systems/<its name>.cpp, the editor's build makes a
//   library of it, replaced in the running game when it's rebuilt.
// - A library using another's declared types lists it in its
//   `dependencies` (GameInterface::plugins), as for the others: they belong
//   to the first one loaded that declares them.

namespace ecs::detail {

// A COMPONENT's fields, in the order they're written.
template<typename Component>
SOLYPENGINE_HIDDEN std::vector<void (*)(ComponentDescription<Component>&)>& declared_fields()
{
    static std::vector<void (*)(ComponentDescription<Component>&)> fields;
    return fields;
}

template<typename Component>
SOLYPENGINE_HIDDEN bool declare_field(void (*describe)(ComponentDescription<Component>&))
{
    declared_fields<Component>().push_back(describe);
    return true;
}

template<typename Component>
SOLYPENGINE_HIDDEN void register_declared(registry& reg)
{
    for (ComponentInfo const *info : reg.component_infos())
        if (info->type == typeid(Component) && info->described)
            return;
    auto description = reg.describe_component<Component>();
    for (auto const describe : declared_fields<Component>())
        describe(description);
    if constexpr (requires { Component::describe(description); })
        Component::describe(description);
}

template<typename T>
SOLYPENGINE_HIDDEN std::string declared_name()
{
    return readable_type_name(typeid(T));
}

template<typename Component>
SOLYPENGINE_HIDDEN bool declare_component()
{
    declarations().components.push_back({ &declared_name<Component>, &register_declared<Component> });
    return true;
}

template<typename System>
SOLYPENGINE_HIDDEN void setup_declared([[maybe_unused]] SystemSetup& setup)
{
    if constexpr (requires { System::setup(setup); })
        System::setup(setup);
}

template<typename System>
SOLYPENGINE_HIDDEN std::unique_ptr<ISystem> make_declared()
{
    static_assert(std::is_default_constructible_v<System>,
        "SYSTEM : it needs constructor arguments, add it in on_init instead");
    return std::make_unique<System>();
}

// Where each system is a library (cmake/SplitSystems.cmake), those whose
// code is in another one than this: ";EnemyAISystem;HudSystem;".
#ifndef SOLYPENGINE_SYSTEMS_ELSEWHERE
    #define SOLYPENGINE_SYSTEMS_ELSEWHERE ""
#endif

consteval bool is_declared_here(std::string_view name)
{
    std::string_view const elsewhere = SOLYPENGINE_SYSTEMS_ELSEWHERE;
    for (std::size_t at = elsewhere.find(name); at != std::string_view::npos; at = elsewhere.find(name, at + 1))
        if (at > 0 && elsewhere[at - 1] == ';' && elsewhere[at + name.size()] == ';')
            return false;
    return true;
}

template<typename System, bool here>
SOLYPENGINE_HIDDEN bool declare_system()
{
    if constexpr (here)
        declarations().systems.push_back({ &declared_name<System>, &setup_declared<System>, &make_declared<System> });
    return here;
}

// What gives FIELD the type it's in.
template<typename Component>
struct DeclaredComponent {
    using Self = Component;
};

}

// Registering a component is a lot of code, made again by every file its
// header is in. A game may have it in one only: the others are compiled with
// SOLYPENGINE_COMPONENTS_ELSEWHERE, where a COMPONENT is but a struct. The one
// without it includes them all (solypengine_components_in, CMakeLists.txt).
#ifdef SOLYPENGINE_COMPONENTS_ELSEWHERE

#define COMPONENT(Name) struct Name : ::ecs::detail::DeclaredComponent<Name>
#define SOLYPENGINE_DECLARE_FIELD(name, ...)

#else

#define COMPONENT(Name)                                                                                  \
    struct Name;                                                                                         \
    SOLYPENGINE_HIDDEN inline bool const Name##_declared = ::ecs::detail::declare_component<Name>();     \
    struct Name : ::ecs::detail::DeclaredComponent<Name>

#define SOLYPENGINE_DECLARE_FIELD(name, ...)                                                             \
    SOLYPENGINE_HIDDEN static inline bool const name##_declared = ::ecs::detail::declare_field<Self>(    \
        [](::ecs::ComponentDescription<Self>& description) { description.__VA_ARGS__; });

#endif

#define FIELD(type, name, value, ...)                                                                    \
    type name = value;                                                                                   \
    SOLYPENGINE_DECLARE_FIELD(name, field(#name, &Self::name) __VA_OPT__(.) __VA_ARGS__)

// Shown, not edited nor saved: what a system computes.
#define READ_ONLY_FIELD(type, name, value)                                                               \
    type name = value;                                                                                   \
    SOLYPENGINE_DECLARE_FIELD(name, read_only(#name, &Self::name))

// Then the names of the enum's values, which must go 0, 1, 2...
#define ENUM_FIELD(type, name, value, ...)                                                               \
    type name = value;                                                                                   \
    SOLYPENGINE_DECLARE_FIELD(name, enumeration(#name, &Self::name, { __VA_ARGS__ }))

#define SYSTEM(Name, ...)                                                                                \
    struct Name;                                                                                         \
    SOLYPENGINE_HIDDEN inline bool const Name##_declared =                                               \
        ::ecs::detail::declare_system<Name, ::ecs::detail::is_declared_here(#Name)>();                   \
    struct Name : public ::ecs::BaseSystem<__VA_ARGS__>
