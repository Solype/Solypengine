#pragma once

#include "ecs/Entity.hpp"
#include "graphics/Color.hpp"
#include "graphics/RenderId.hpp"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <variant>
#include <vector>

namespace ecs {

class registry;

// A field's value, whatever the component: what a tool (the editor's
// inspector) shows and edits without knowing the component's type. Any
// integer goes through std::int64_t, an enum too (see FieldInfo::labels).
using FieldValue = std::variant<
    bool, std::int64_t, float,
    glm::vec2, glm::vec3, glm::vec4, glm::quat,
    renderer::Color, std::string, renderer::AssetId,
    std::optional<ecs::entity>
>;

struct FieldInfo {
    std::string name;
    // `component` points to the component the field belongs to
    // (ComponentInfo::find).
    std::function<FieldValue(void const *component)> get;
    // Takes the alternative `get` returns. Empty: the field is read-only.
    std::function<void(void *component, FieldValue const& value)> set;
    // Enums: the name of each value, from 0. Empty for everything else.
    std::vector<std::string> labels;
    // Numbers: what they are kept within when edited, and how much they
    // change per pixel dragged (0: up to the tool).
    float min = std::numeric_limits<float>::lowest();
    float max = std::numeric_limits<float>::max();
    float step = 0.0f;
    // Integers: shown in hexadecimal (channel masks, flags).
    bool is_mask = false;
};

// What the registry knows of a component type without its C++ type: made
// by registry::register_component, completed by describe_component, gone
// with the component type (its functions are the registering library's
// code).
struct ComponentInfo {
    std::type_index type;
    // The type's name, namespaces included ("physics::RigidBody3D").
    std::string name;
    // describe_component was called: no fields means there are none, not
    // that nobody listed them.
    bool described = false;
    std::vector<FieldInfo> fields;

    // The entity's component, nullptr if it has none.
    void *(*find)(registry&, entity const&) = nullptr;
    // Gives the entity a default one. nullptr if the type has no default
    // constructor.
    void (*add)(registry&, entity const&) = nullptr;
    void (*remove)(registry&, entity const&) = nullptr;

    // `name` without its namespaces.
    std::string short_name() const;
};

// Lists a component's fields, see registry::describe_component:
//
//   reg.describe_component<Light>()
//       .enumeration("type", &Light::type, { "Ambient", "Directional" })
//       .field("range", &Light::range).range(0.0f, 5000.0f)
//       .property("speed", [](Light const& l) { return l.speed(); },
//                          [](Light& l, float v) { l.set_speed(v); });
//
// range(), step() and mask() apply to the field just before them.
template<typename Component>
class ComponentDescription {
public:
    explicit ComponentDescription(ComponentInfo& info) : _info(info)
    {
        _info.described = true;
        _info.fields.clear();
    }

    template<typename T>
    ComponentDescription& field(std::string name, T Component::*member)
    {
        add_read_only(std::move(name), member);
        _info.fields.back().set = [member](void *component, FieldValue const& value) {
            static_cast<Component *>(component)->*member = from_value<T>(value);
        };
        return *this;
    }

    // Shown, not edited: what a system computes.
    template<typename T>
    ComponentDescription& read_only(std::string name, T Component::*member)
    {
        add_read_only(std::move(name), member);
        return *this;
    }

    // An enum whose values go 0, 1, 2... in the order of `labels`.
    template<typename T>
    ComponentDescription& enumeration(std::string name, T Component::*member, std::vector<std::string> labels)
    {
        static_assert(std::is_enum_v<T>, "ComponentDescription::enumeration : not an enum");
        field(std::move(name), member);
        _info.fields.back().labels = std::move(labels);
        return *this;
    }

    // A field behind functions: `get(Component const&)`, and
    // `set(Component&, value)` with what `get` returns.
    template<typename Get, typename Set>
    ComponentDescription& property(std::string name, Get get, Set set)
    {
        using T = std::decay_t<std::invoke_result_t<Get, Component const&>>;
        FieldInfo info;
        info.name = std::move(name);
        info.get = [get](void const *component) { return to_value<T>(get(*static_cast<Component const *>(component))); };
        info.set = [set](void *component, FieldValue const& value) {
            set(*static_cast<Component *>(component), from_value<T>(value));
        };
        _info.fields.push_back(std::move(info));
        return *this;
    }

    ComponentDescription& range(float min, float max)
    {
        _info.fields.back().min = min;
        _info.fields.back().max = max;
        return *this;
    }

    ComponentDescription& step(float step)
    {
        _info.fields.back().step = step;
        return *this;
    }

    ComponentDescription& mask()
    {
        _info.fields.back().is_mask = true;
        return *this;
    }

private:
    template<typename T>
    static constexpr bool is_integer = std::is_enum_v<T> || (std::is_integral_v<T> && !std::is_same_v<T, bool>);

    template<typename T>
    static FieldValue to_value(T const& value)
    {
        if constexpr (is_integer<T>)
            return FieldValue(std::in_place_type<std::int64_t>, static_cast<std::int64_t>(value));
        else
            return FieldValue(std::in_place_type<T>, value);
    }

    template<typename T>
    static T from_value(FieldValue const& value)
    {
        if constexpr (std::is_enum_v<T>) {
            return static_cast<T>(std::get<std::int64_t>(value));
        } else if constexpr (is_integer<T>) {
            // Into T's own range, rather than wrapping around.
            using Limits = std::numeric_limits<T>;
            std::int64_t const low = std::is_signed_v<T> ? static_cast<std::int64_t>(Limits::min()) : 0;
            std::int64_t const high = sizeof(T) < sizeof(std::int64_t) || std::is_signed_v<T>
                ? static_cast<std::int64_t>(Limits::max()) : std::numeric_limits<std::int64_t>::max();
            return static_cast<T>(std::clamp(std::get<std::int64_t>(value), low, high));
        } else {
            return std::get<T>(value);
        }
    }

    template<typename T>
    void add_read_only(std::string name, T Component::*member)
    {
        FieldInfo info;
        info.name = std::move(name);
        info.get = [member](void const *component) {
            return to_value<T>(static_cast<Component const *>(component)->*member);
        };
        _info.fields.push_back(std::move(info));
    }

    ComponentInfo& _info;
};

namespace detail {

// A type's name as written in C++ (typeid's is mangled).
std::string readable_type_name(std::type_index type);

}

}
