#include "ecs/SystemManager.hpp"
#include "ecs/Command.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemContext.hpp"
#include <algorithm>
#include <iostream>
#include <type_traits>
#include <utility>
#include <variant>

using SysId = ecs::SystemManager::SystemId;
using GrpId = ecs::SystemManager::GroupSystemId;
using Manager = ecs::SystemManager;

struct WaitingGroups
{
    size_t nb_task_left;
    GrpId grp;
};

void Manager::run(float dt, SystemContext &sys_con, Command &command)
{
    std::list<NodeRef> stack;
    std::list<WaitingGroups> grps;

    for (auto elem: this->_independant_elems) {
        stack.push_back(elem);
    }
    for (auto& elem : stack)
    {
        std::visit([this, &stack, dt, &sys_con, &command](auto&& node)
        {
            using SelfT = std::decay_t<decltype(node)>;

            if constexpr (std::is_same_v<SelfT, ISystem*>) {
                if (is_system_enabled(node))
                    node->run(dt, sys_con, command);
            } else {
                auto it = _group_infos.find(node);
                if (it == _group_infos.end() || !it->second.is_enabled)
                    return;

                for (ISystem* sys : it->second.systems)
                    if (is_system_enabled(sys))
                        sys->run(dt, sys_con, command);
            }
        }, elem.node);
    }
}

bool Manager::NodeRef::operator==(NodeRef const& other) const
{
    return node == other.node;
}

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

SysId Manager::add_system(std::unique_ptr<ISystem> sys)
{
    ISystem* raw = sys.get();
    this->_all_systems.push_back(std::move(sys));
    this->_system_info[raw] = SystemInfo{.components_needed = raw->get_dependencies() };
    this->add_to_independant_pool(Manager::NodeRef {.node = raw});
    SysId id = SysId(this, raw);
    auto my_deps = raw->get_dependencies();

    for (auto& [otherPtr, otherInfo] : _system_info)
    {
        if (otherPtr == raw)
            continue;

        auto other_deps = otherPtr->get_dependencies();
        bool conflict = std::any_of(my_deps.begin(), my_deps.end(), [&](std::type_index t)
        {
            return std::find(other_deps.begin(), other_deps.end(), t) != other_deps.end();
        });

        if (conflict) {
            id.depends_on(SystemId(this, otherPtr));
        }
    }

    return id;
}

SysId Manager::add_system(std::unique_ptr<ISystem> sys, std::string const& groupname)
{
    SysId id = this->add_system(std::move(sys));
    this->assign_to_group(id._ptr, groupname);
    return id;
}

GrpId Manager::declare_group(std::string const& name)
{
    this->get_or_create_group(name);
    return GrpId(this, name);
}

void Manager::add_dependency(NodeRef self, NodeRef other)
{
    // self depends on other : self.depends_on += other, other.relying += self
    std::visit([this, &other](auto&& selfNode) {
        using SelfT = std::decay_t<decltype(selfNode)>;

        if constexpr (std::is_same_v<SelfT, ISystem*>) {
            _system_info.at(selfNode).depends_on.push_back(other);
        } else { // SelfT == std::string (nom de groupe)
            get_or_create_group(selfNode).depends_on.push_back(other);
        }
    }, self.node);

    remove_from_independant_pool(self);

    std::visit([this, &self](auto&& otherNode) {
        using OtherT = std::decay_t<decltype(otherNode)>;

        if constexpr (std::is_same_v<OtherT, ISystem*>) {
            _system_info.at(otherNode).relying.push_back(self);
        } else { // OtherT == std::string (nom de groupe)
            get_or_create_group(otherNode).relying.push_back(self);
        }
    }, other.node);
}

void Manager::set_enabled(ISystem* sys, bool enabled)
{
    auto it = this->_system_info.find(sys);

    if (it == this->_system_info.end()) {
        std::cerr << "Warning, you are trying to modify a system that is not registered" << std::endl;
        return;
    }
    it->second.is_enabled = enabled;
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

void Manager::assign_to_group(ISystem* sys, std::string const& groupname)
{
    auto it_sys = this->_system_info.find(sys);

    if (it_sys == this->_system_info.end()) {
        std::cerr << "Warning, you are trying to get informations of a system that is not registered" << std::endl;
        return;
    }
    auto &grp = this->get_or_create_group(groupname);
    if  (it_sys->second.groupname.has_value()) {
        remove_from_group(sys);
    }
    remove_from_independant_pool(Manager::NodeRef { .node = sys });
    grp.systems.push_back(sys);
    it_sys->second.groupname = groupname;
}

void Manager::remove_from_group(ISystem* sys)
{
    auto it_sys = this->_system_info.find(sys);

    if (it_sys == this->_system_info.end()) {
        std::cerr << "Warning, you are trying to get informations of a system that is not registered" << std::endl;
        return;
    }
    if (!it_sys->second.groupname.has_value()) {
        return;
    }
    auto &grp = this->get_or_create_group(it_sys->second.groupname.value());
    auto it = std::find(grp.systems.begin(), grp.systems.end(), sys);
    if (it != grp.systems.end()) {
        grp.systems.erase(it);
    }
    if (it_sys->second.depends_on.empty()) {
        this->add_to_independant_pool(Manager::NodeRef { .node = sys });
    }
    it_sys->second.groupname.reset();
}

Manager::GroupInfo &Manager::get_or_create_group(std::string const &name)
{
    auto it = this->_group_infos.find(name);
    if (it == this->_group_infos.end()) {
        add_to_independant_pool(Manager::NodeRef {.node = name});
        return this->_group_infos.emplace(name, GroupInfo{}).first->second;
    }
    return it->second;
}

void Manager::set_group_enabled(std::string const &name, bool enable)
{
    this->get_or_create_group(name).is_enabled = enable;
}

bool Manager::is_group_enabled(std::string const& name) const
{
    auto it = this->_group_infos.find(name);

    if (it == this->_group_infos.end()) {
        return false;
    }
    return it->second.is_enabled;
}
