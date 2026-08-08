#include "ecs/SystemManager.hpp"

using SysId = ecs::SystemManager::SystemId;
using GrpId = ecs::SystemManager::GroupSystemId;

GrpId::GroupSystemId(SystemManager* manager, std::string name) :
_name(name), _manager(manager)
{}


bool GrpId::operator==(GroupSystemId const& other) const
{
    return this->_name == other._name;
}

void GrpId::depends_on(GroupSystemId const& other)
{
    this->_manager->add_dependency(
        NodeRef{ .node = this->_name },
        NodeRef{ .node = other._name }
    );
}

void GrpId::depends_on(SysId const &other)
{
    this->_manager->add_dependency(
        NodeRef{ .node = this->_name },
        NodeRef{ .node = other._ptr }
    );
}

void GrpId::disable()
{
    this->_manager->set_group_enabled(this->_name, false);
}

void GrpId::enable()
{
    this->_manager->set_group_enabled(this->_name, true);
}

bool GrpId::is_enabled() const
{
    return this->_manager->is_group_enabled(this->_name);
}
