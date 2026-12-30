#include "ecs/Declarations.hpp"
#include "ecs/Registry.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

template<typename Declared>
std::vector<Declared> by_name(std::vector<Declared> list)
{
    // Stable: of two the same, the first one counts.
    std::stable_sort(list.begin(), list.end(), [](Declared const& a, Declared const& b) { return a.name() < b.name(); });
    return list;
}

}

void ecs::Declarations::register_components(registry& reg) const
{
    for (Component const& component : by_name(components))
        component.apply(reg);
}

std::string ecs::detail::type_name_in(std::string signature)
{
    // "... [with T = bullethell::HudSystem]", "... [T = bullethell::HudSystem]"
    std::string const start = "T = ";
    if (auto const at = signature.find(start); at != std::string::npos) {
        signature.erase(0, at + start.size());
        signature.resize(signature.rfind(']'));
    }
    // As GCC and the demangler call it.
    std::string const anonymous = "{anonymous}";
    for (std::size_t at; (at = signature.find(anonymous)) != std::string::npos;)
        signature.replace(at, anonymous.size(), "(anonymous namespace)");
    return signature;
}

ecs::SystemSetup ecs::Declarations::setup_of(System const& system)
{
    SystemSetup setup;
    system.setup(setup);
    return setup;
}

bool ecs::Declarations::is_wanted(registry& reg, SystemSetup const& setup)
{
    return std::all_of(setup._conditions.begin(), setup._conditions.end(),
        [&](auto const& condition) { return condition(reg); });
}

void ecs::Declarations::order(registry& reg, System const& system, SystemSetup const& setup, bool report)
{
    std::string const name = system.name();
    auto self = reg.systems().find_system(name);
    if (!self)
        return;
    bool const ordered = self->address()->get_category() == SystemCategory::Game;

    for (auto const& wanted : setup._orders) {
        auto other = reg.systems().find_system(wanted.other);
        if (ordered && other) {
            if (wanted.after)
                self->depends_on(*other);
            else
                other->depends_on(*self);
        } else if (report && !ordered) {
            std::fprintf(stderr, "%s: not a Game system, it can't be ordered with %s\n", name.c_str(), wanted.other.c_str());
        } else if (report) {
            std::fprintf(stderr, "%s: there is no %s to be ordered with\n", name.c_str(), wanted.other.c_str());
        }
    }
}

void ecs::Declarations::add_systems(registry& reg) const
{
    std::vector<std::pair<System, SystemSetup>> added;

    for (System const& system : by_name(systems)) {
        if (reg.systems().find_system(system.name()))
            continue;
        SystemSetup setup = setup_of(system);
        if (!is_wanted(reg, setup))
            continue;
        reg.systems().add_system(system.make());
        added.emplace_back(system, std::move(setup));
    }
    // Once they are all there: they may name each other.
    for (auto const& [system, setup] : added)
        order(reg, system, setup, true);
}

bool ecs::Declarations::replace_system(registry& reg, System const& system) const
{
    std::string const name = system.name();
    SystemSetup const setup = setup_of(system);
    auto const current = reg.systems().find_system(name);

    if (!is_wanted(reg, setup)) {
        if (current)
            reg.unload_system(*current);
        return true;
    }
    auto instance = system.make();
    auto const infos = reg.component_infos();
    auto components = instance->get_read_dependencies();
    components.merge(instance->get_write_dependencies());
    for (auto const& component : components) {
        // Gone with its plugin, say (registry::unload_component).
        if (std::none_of(infos.begin(), infos.end(), [&](auto const *info) { return info->type == component; })) {
            std::fprintf(stderr, "%s: there is no component %s\n", name.c_str(),
                detail::readable_type_name(component).c_str());
            return false;
        }
    }
    if (current)
        reg.replace_system(*current, std::move(instance));
    else
        reg.systems().add_system(std::move(instance));

    for (System const& other : systems)
        if (other.name() != name)
            order(reg, other, setup_of(other), false);
    order(reg, system, setup, true);
    try {
        reg.systems().build_dependencies(false);
    } catch (std::runtime_error const& e) {
        std::fprintf(stderr, "%s: %s\n", name.c_str(), e.what());
        reg.unload_system(*reg.systems().find_system(name));
        return false;
    }
    return true;
}
