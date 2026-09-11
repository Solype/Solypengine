 #include "ecs/SystemManager.hpp"

 using SysId = ecs::SystemManager::SystemId;
 // using GrpId = ecs::SystemManager::GroupSystemId;

SysId::SystemId(SystemManager* manager, ISystem* ptr) :
_ptr(ptr), _manager(manager)
{}

bool SysId::operator==(SystemId const& other) const
{
    return this->_ptr == other._ptr;
}

void SysId::depends_on(SystemId const& other)
{
    this->_manager->add_dependency(
        NodeRef{ .node = this->_ptr },
        NodeRef{ .node = other._ptr }
    );
}

// void SysId::depends_on(GrpId const& other)
// {
//     this->_manager->add_dependency(
//         NodeRef{ .node = this->_ptr },
//         NodeRef{ .node = other._name }
//     );
// }

void SysId::disable()
{
    this->_manager->set_enabled(this->_ptr, false);
}

void SysId::enable()
{
    this->_manager->set_enabled(this->_ptr, true);
}

bool SysId::is_enabled() const
{
    return this->_manager->is_system_enabled(this->_ptr);
}

// void SysId::add_to_group(std::string const& groupname)
// {
//     this->_manager->assign_to_group(this->_ptr, groupname);
// }

// void SysId::remove_from_group()
// {
//     this->_manager->remove_from_group(this->_ptr);
// }
