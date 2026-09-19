 #include "ecs/SystemManager.hpp"

 using SysId = ecs::SystemManager::SystemId;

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
