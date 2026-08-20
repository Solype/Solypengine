#pragma once

#include <memory>
#include <unordered_set>
#include <string>
#include <typeindex>
#include <vector>
#include <variant>
#include <unordered_map>
#include <optional>
#include "ecs/ISystem.hpp"
#include "ecs/SystemContext.hpp"

namespace ecs {

class SystemRunner;

class SystemManager {
public:
    using system = std::unique_ptr<ISystem>;
    class GroupSystemId;

    class SystemId {
    public:
        bool operator==(SystemId const& other) const;

        void depends_on(SystemId const& other);
        void depends_on(GroupSystemId const& other);
        void disable();
        void enable();
        bool is_enabled() const;
        void add_to_group(std::string const& groupname);
        void remove_from_group();
        void add_component_dependency(std::type_index type);

    private:
        friend class SystemManager;
        SystemId(SystemManager* manager, ISystem* ptr);

        ISystem* _ptr;
        SystemManager* _manager;
    };

    class GroupSystemId {
    public:
        bool operator==(GroupSystemId const& other) const;

        void depends_on(GroupSystemId const& other);
        void depends_on(SystemId const& other);
        void disable();
        void enable();
        bool is_enabled() const;

    private:
        friend class SystemManager;
        GroupSystemId(SystemManager* manager, std::string name);

        std::string _name;
        SystemManager* _manager;
    };

    SystemManager() = default;

    SystemId add_system(system sys);
    SystemId add_system(std::unique_ptr<ISystem> sys, std::string const& groupname);

    GroupSystemId declare_group(std::string const& name);

    void run(float dt, SystemContext& sys_con, Command &command);

private:
    friend class SystemId;
    friend class GroupSystemId;
    friend class SystemRunner;

    // Generic reference to a node graph : either an isolated
    // syste (ISystem*), or a full group (groupname).
    struct NodeRef {
        std::variant<ISystem*, std::string> node;
        bool operator==(NodeRef const& other) const;
    };

    friend struct ::std::hash<ecs::SystemManager::NodeRef>;

    struct SystemInfo {
        bool is_enabled = true;
        std::optional<std::string> groupname;
        std::vector<NodeRef> depends_on; // previous (system or group)
        std::vector<NodeRef> relying;    // next (system ou group)
        std::unordered_set<std::type_index> components_needed;
    };

    struct GroupInfo {
        std::vector<ISystem*> systems;
        std::vector<NodeRef> depends_on; // previous (system or group)
        std::vector<NodeRef> relying;    // next (system ou group)
        bool is_enabled = true;
    };

    // --- opérations internes utilisées par SystemId / GroupSystemId ---
    void add_dependency(NodeRef self, NodeRef other);
    void set_enabled(ISystem* sys, bool enabled);
    bool is_system_enabled(ISystem* sys) const;
    void assign_to_group(ISystem* sys, std::string const& groupname);
    void remove_from_group(ISystem* sys);

    GroupInfo& get_or_create_group(std::string const& name);
    void set_group_enabled(std::string const& name, bool enabled);
    bool is_group_enabled(std::string const& name) const;

    void add_to_independant_pool(NodeRef);
    void remove_from_independant_pool(NodeRef);

    std::vector<NodeRef> _independant_elems;
    std::vector<system> _all_systems;
    std::unordered_map<ISystem*, SystemInfo> _system_info;
    std::unordered_map<std::string, GroupInfo> _group_infos;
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
