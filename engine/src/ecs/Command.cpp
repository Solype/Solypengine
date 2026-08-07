#include "ecs/Command.hpp"

namespace ecs {

Command::Command(registry& reg) : _reg(reg)
{
}

void Command::delete_entity(entity e)
{
    _to_delete.push_back(e);
}

void Command::flush()
{
    // printf("flushing !\n");
    for (auto& op : _create_ops) {
        op(_reg);
    }
    _create_ops.clear();

    for (entity e : _to_delete) {
        _reg.delete_entity(e);
    }
    _to_delete.clear();
}

}
