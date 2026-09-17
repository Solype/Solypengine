#pragma once

#include <memory>
#include <unordered_set>
#include <typeindex>
#include <vector>
#include <unordered_map>
#include <optional>
#include "ecs/ISystem.hpp"
#include "ecs/SystemCategory.hpp"

namespace ecs {

class SystemRunner;

class SystemManager {
public:
    using system = std::unique_ptr<ISystem>;
    // class GroupSystemId;

    class SystemId {
    public:
        bool operator==(SystemId const& other) const;

        void depends_on(SystemId const& other);
        void disable();
        void enable();
        bool is_enabled() const;
        void add_component_dependency(std::type_index type);

    private:
        friend class SystemManager;
        SystemId(SystemManager* manager, ISystem* ptr);

        ISystem* _ptr;
        SystemManager* _manager;
    };

    SystemManager() = default;

    SystemId add_system(system sys);

    void build_dependencies();

private:
    friend class SystemId;
    friend class SystemRunner;

    // Generic reference to a node graph : either an isolated
    // syste (ISystem*), or a full group (groupname).
    struct NodeRef {
        // std::variant<ISystem*> node;
        ISystem* node;
        bool operator==(NodeRef const& other) const;
    };

    friend struct ::std::hash<ecs::SystemManager::NodeRef>;

    struct SystemInfo {
        bool is_enabled = true;
        SystemCategory category = SystemCategory::Game;
        std::vector<NodeRef> depends_on; // previous (system or group)
        std::vector<NodeRef> auto_depends_on;
        std::vector<NodeRef> relying;    // next (system ou group)
        std::unordered_set<std::type_index> components_needed;
    };

    // struct GroupInfo {
    //     std::vector<ISystem*> systems;
    //     std::vector<NodeRef> depends_on; // previous (system or group)
    //     std::vector<NodeRef> auto_depends_on;
    //     std::vector<NodeRef> relying;    // next (system ou group)
    //     bool is_enabled = true;
    // };

    // --- internal operation used by SystemId / GroupSystemId ---
    void add_dependency(NodeRef self, NodeRef other);
    void set_enabled(ISystem* sys, bool enabled);
    bool is_system_enabled(ISystem* sys) const;
    // void assign_to_group(ISystem* sys, std::string const& groupname);
    // void remove_from_group(ISystem* sys);

    // GroupInfo& get_or_create_group(std::string const& name);
    // void set_group_enabled(std::string const& name, bool enabled);
    // bool is_group_enabled(std::string const& name) const;

    void add_to_independant_pool(NodeRef);
    void remove_from_independant_pool(NodeRef);

    // --- Dependency component
    std::unordered_set<std::type_index> get_node_components(NodeRef const& node) const;

    std::optional<std::size_t> try_place_in_layer(
        NodeRef const& node,
        std::unordered_set<std::type_index> const& comps,
        std::size_t min_layer,
        std::vector<std::vector<NodeRef>>& layers,
        std::vector<std::vector<std::unordered_set<std::type_index>>>& element_comps) const;

    bool layer_has_conflict(
        std::unordered_set<std::type_index> const& comps,
        std::vector<std::unordered_set<std::type_index>> const& existing_at_layer) const;

    std::size_t assign_layer(
            ISystem* sys,
            std::unordered_map<ISystem*, std::size_t>& assigned,
            std::unordered_set<ISystem*>& visiting,
            std::vector<std::vector<NodeRef>>& layers,
            std::vector<std::vector<std::unordered_set<std::type_index>>>& element_comps) const;

    void print_layers(std::vector<std::vector<NodeRef>> const& layers) const;
    void apply_layers_as_dependencies(std::vector<std::vector<NodeRef>> const& layers);
    void add_auto_dependency(NodeRef self, NodeRef other);

    bool consume_dirty();

    std::vector<NodeRef> _independant_elems;
    std::vector<system> _all_systems;
    std::unordered_map<ISystem*, SystemInfo> _system_info;
    // std::unordered_map<std::string, GroupInfo> _group_infos;
    bool _dirty = true;
};

} // namespace ecs


namespace std {
    template <>
    struct hash<ecs::SystemManager::NodeRef> {
        std::size_t operator()(ecs::SystemManager::NodeRef const& ref) const noexcept {
            return std::hash<decltype(ref.node)>{}(ref.node);
        }
    };
}
