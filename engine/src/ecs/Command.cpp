#include "ecs/Command.hpp"

namespace ecs {

Command::Command(registry& reg) : _reg(reg)
{
}

void Command::delete_entity(entity e)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _to_delete.push_back(e);
}

void Command::flush()
{
    // Unguarded: only ever called after every Game system has joined (see
    // registry::run_systems), so nothing else can be touching these lists.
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
