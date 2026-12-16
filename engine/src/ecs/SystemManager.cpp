#include "ecs/SystemManager.hpp"
#include "ecs/ComponentInfo.hpp"
#include "ecs/ISystem.hpp"
#include <algorithm>
#include <iostream>
#include <typeindex>
#include <unordered_set>
#include <utility>
#include <vector>

using SysId = ecs::SystemManager::SystemId;
using Manager = ecs::SystemManager;

bool Manager::NodeRef::operator==(NodeRef const& other) const
{
    return node == other.node;
}

std::unordered_set<std::type_index> Manager::get_node_components(NodeRef const& node) const
{
    std::unordered_set<std::type_index> comps;
    SystemInfo const& infos = _system_info.at(node.node);
    comps = infos.components_needed;
    return comps;
}

bool Manager::layer_has_conflict(
    std::unordered_set<std::type_index> const& comps,
    std::vector<std::unordered_set<std::type_index>> const& existing_at_layer) const
{
    for (auto const& existing_comps : existing_at_layer)
        for (auto const& comp : comps)
            if (existing_comps.contains(comp))
                return true;
    return false;
}

std::optional<std::size_t> Manager::try_place_in_layer(
    NodeRef const& node,
    std::unordered_set<std::type_index> const& comps,
    std::size_t min_layer,
    std::vector<std::vector<NodeRef>>& layers,
    std::vector<std::vector<std::unordered_set<std::type_index>>>& element_comps) const
{
    for (std::size_t i = min_layer; i < layers.size(); ++i)
    {
        if (!layer_has_conflict(comps, element_comps[i]))
        {
            layers[i].push_back(node);
            element_comps[i].push_back(comps);
            return i;
        }
    }
    return std::nullopt;
}

std::size_t Manager::assign_layer(
    ISystem* sys,
    std::unordered_map<ISystem*, std::size_t>& assigned,
    std::unordered_set<ISystem*>& visiting,
    std::vector<std::vector<NodeRef>>& layers,
    std::vector<std::vector<std::unordered_set<std::type_index>>>& element_comps) const
{
    if (auto it = assigned.find(sys); it != assigned.end())
        return it->second;

    if (!visiting.insert(sys).second)
        throw std::runtime_error("SystemManager: cyclic dependency detected");

    auto const& info = _system_info.at(sys);

    std::size_t min_layer = 0;
    for (auto const& dep : info.depends_on)
        min_layer = std::max(min_layer, assign_layer(dep.node, assigned, visiting, layers, element_comps) + 1);

    NodeRef node{ sys };
    auto comps = get_node_components(node);

    std::size_t chosen;
    if (auto placed = try_place_in_layer(node, comps, min_layer, layers, element_comps))
    {
        chosen = *placed;
    }
    else
    {
        layers.push_back({ node });
        element_comps.push_back({ std::move(comps) });
        chosen = layers.size() - 1;
    }

    assigned[sys] = chosen;
    visiting.erase(sys);
    return chosen;
}

void Manager::build_dependencies(bool verbose)
{
    // Start over from the explicit dependencies: relying and the
    // independent pool also hold the previous call's auto dependencies,
    // and a system counted twice in relying would be released early.
    _independant_elems.clear();
    for (auto& [sys, info] : _system_info) {
        info.auto_depends_on.clear();
        info.relying.clear();
    }
    for (auto& sys : _all_systems) {
        SystemInfo const& info = _system_info.at(sys.get());
        for (auto const& dep : info.depends_on)
            _system_info.at(dep.node).relying.push_back(NodeRef{ sys.get() });
        if (info.depends_on.empty())
            _independant_elems.push_back(NodeRef{ sys.get() });
    }

    std::vector<std::vector<NodeRef>> layers;
    std::vector<std::vector<std::unordered_set<std::type_index>>> element_comps;
    std::unordered_map<ISystem*, std::size_t> assigned;
    std::unordered_set<ISystem*> visiting;

    // Iterate _all_systems (registration order), not _system_info (an
    // unordered_map keyed by ISystem* — iteration order is unspecified and
    // can depend on heap addresses). Two systems with no explicit
    // depends_on() that conflict on a component get separated into
    // different layers by try_place_in_layer(), but *which one* claims the
    // earlier layer is whichever assign_layer() reaches first — so without
    // a deterministic drive order, that tie-break (and therefore whether a
    // system sees this frame's or last frame's data from a conflicting
    // predecessor) could silently vary across runs/platforms.
    for (auto& sys : _all_systems)
        if (_system_info.at(sys.get()).category == SystemCategory::Game)
            assign_layer(sys.get(), assigned, visiting, layers, element_comps);

    apply_layers_as_dependencies(layers);
    if (verbose)
        print_layers(layers);
}

void Manager::set_owner(std::string owner)
{
    _owner = std::move(owner);
}

std::vector<ecs::ISystem const*> Manager::remove_systems_of(std::string const& owner)
{
    return remove_systems_if([&](ISystem*, SystemInfo const& info) { return info.owner == owner; });
}

std::vector<ecs::ISystem const*> Manager::remove_systems_using(std::type_index component)
{
    return remove_systems_if([&](ISystem* sys, SystemInfo const& info) {
        if (!info.components_needed.contains(component))
            return false;
        std::cerr << "[SystemManager] removing " << typeid(*sys).name() << ": it uses "
                  << component.name() << ", which is being unloaded" << std::endl;
        return true;
    });
}

std::vector<ecs::ISystem const*> Manager::remove_system(SystemId const& id)
{
    return remove_systems_if([&](ISystem* sys, SystemInfo const&) { return sys == id._ptr; });
}

std::vector<ecs::ISystem const*> Manager::remove_systems_if(
    std::function<bool(ISystem*, SystemInfo const&)> const& matches)
{
    std::vector<ISystem const*> removed;

    for (auto const& sys : _all_systems)
        if (matches(sys.get(), _system_info.at(sys.get())))
            removed.push_back(sys.get());
    if (removed.empty())
        return removed;

    auto is_removed = [&](NodeRef const& ref) {
        return std::find(removed.begin(), removed.end(), ref.node) != removed.end();
    };
    for (auto const* sys : removed)
        _system_info.erase(const_cast<ISystem*>(sys));
    for (auto& [sys, info] : _system_info) {
        std::erase_if(info.depends_on, is_removed);
        std::erase_if(info.auto_depends_on, is_removed);
        std::erase_if(info.relying, is_removed);
    }
    std::erase_if(_independant_elems, is_removed);
    // Destroys them: their code (a plugin's) must still be loaded.
    std::erase_if(_all_systems, [&](system const& sys) {
        return std::find(removed.begin(), removed.end(), sys.get()) != removed.end();
    });
    _dirty = true;
    return removed;
}


void Manager::apply_layers_as_dependencies(std::vector<std::vector<NodeRef>> const& layers)
{
    _dirty = true;

    for (auto& [sys, info] : _system_info) {
        info.auto_depends_on.clear();
    }

    for (std::size_t i = 1; i < layers.size(); ++i)
        for (auto const& current : layers[i])
            for (auto const& previous : layers[i - 1])
                add_auto_dependency(current, previous);
}

void Manager::print_layers(std::vector<std::vector<NodeRef>> const& layers) const
{
    std::cout << "\n=== Dependency Layers ===\n";

    for (std::size_t i = 0; i < layers.size(); ++i) {
        std::cout << "Layer " << i << ":\n";

        for (auto const& node : layers[i]) {
            std::cout << "  - System: " << typeid(*node.node).name() << '\n';
            auto const& info = _system_info.at(node.node);
            if (info.components_needed.empty()) {
                std::cout << "      (no component)\n";
                continue;
            }
            for (auto const& comp : info.components_needed)
                std::cout << "      component: " << comp.name() << '\n';
        }
    }
}

SysId Manager::add_system(std::unique_ptr<ISystem> sys)
{
    ISystem* raw = sys.get();
    this->_all_systems.push_back(std::move(sys));
    this->_system_info[raw] = SystemInfo{
        .category = raw->get_category(),
        .components_needed = raw->get_dependencies(),
        .owner = _owner
    };
    this->add_to_independant_pool(Manager::NodeRef {.node = raw});
    this->_dirty = true;
    return SysId(this, raw);
}

std::optional<SysId> Manager::find_system(std::string_view type_name)
{
    for (auto& sys : _all_systems) {
        ISystem& found = *sys;
        if (detail::readable_type_name(typeid(found)) == type_name)
            return SystemId(this, &found);
    }
    return std::nullopt;
}

SysId Manager::replace_system(SystemId const& old, system sys)
{
    auto const same = [&](system const& one) { return one.get() == old._ptr; };
    SystemId const added = add_system(std::move(sys));
    SystemInfo const& before = _system_info.at(old._ptr);
    SystemInfo& after = _system_info.at(added._ptr);
    after.owner = before.owner;
    after.is_enabled = before.is_enabled;

    // Systems without a dependency between them run in this order.
    auto const place = std::find_if(_all_systems.begin(), _all_systems.end(), same);
    std::rotate(place, _all_systems.end() - 1, _all_systems.end());
    remove_system(old);
    return added;
}

//////////////////////////////////////////
/// PRIVATE METHODS
/////////////////////////////////////////

void Manager::add_to_independant_pool(Manager::NodeRef ref)
{
    auto it = std::find(this->_independant_elems.begin(), this->_independant_elems.end(), ref);
    if (it != this->_independant_elems.end()) {
        return;
    }
    this->_independant_elems.push_back(ref);
}

void Manager::remove_from_independant_pool(Manager::NodeRef ref)
{
    auto it = std::find(this->_independant_elems.begin(), this->_independant_elems.end(), ref);
    if (it == this->_independant_elems.end()) {
        return;
    }
    this->_independant_elems.erase(it);
}

void Manager::add_auto_dependency(NodeRef self, NodeRef other)
{
    _system_info.at(self.node).auto_depends_on.push_back(other);
    remove_from_independant_pool(self);
    _system_info.at(other.node).relying.push_back(self);
}

void Manager::add_dependency(NodeRef self, NodeRef other)
{
    SystemInfo const& self_info = _system_info.at(self.node);
    SystemInfo const& other_info = _system_info.at(other.node);

    if (self_info.category != other_info.category) {
        std::cerr
            << "==================================================================\n"
            << "[SystemManager] WARNING: depends_on() ignored\n"
            << "  " << typeid(*self.node).name() << " (" << to_string(self_info.category) << ")"
            << " cannot depend on "
            << typeid(*other.node).name() << " (" << to_string(other_info.category) << ")\n"
            << "  The scheduler only tracks dependencies between systems of the\n"
            << "  same category — a cross-category dependency here would either\n"
            << "  deadlock the frame or crash the thread pool.\n"
            << "==================================================================\n"
            << std::endl;
        return;
    }

    // Said already (both ways round: after<B>() in A, before<A>() in B).
    if (std::find(self_info.depends_on.begin(), self_info.depends_on.end(), other) != self_info.depends_on.end())
        return;

    _system_info.at(self.node).depends_on.push_back(other);
    remove_from_independant_pool(self);
    _system_info.at(other.node).relying.push_back(self);
    _dirty = true;
}

void Manager::set_enabled(ISystem* sys, bool enabled)
{
    auto it = this->_system_info.find(sys);

    if (it == this->_system_info.end()) {
        std::cerr << "Warning, you are trying to modify a system that is not registered" << std::endl;
        return;
    }
    it->second.is_enabled = enabled;
    _dirty = true;
}

bool Manager::consume_dirty()
{
    bool was_dirty = _dirty;
    _dirty = false;
    return was_dirty;
}

bool Manager::is_system_enabled(ISystem* sys) const
{
    auto it = this->_system_info.find(sys);

    if (it == this->_system_info.end()) {
        std::cerr << "Warning, you are trying to get informations of a system that is not registered" << std::endl;
        return false;
    }
    return it->second.is_enabled;
}
