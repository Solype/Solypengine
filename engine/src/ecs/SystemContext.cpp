#include <iostream>

#include "private/ecs/SystemContext.hpp"

class integer
{
    public:
        integer(int val) : val(val) {}
        int get() {
            return val;
        }
        void set(int val) {
            this->val = val;
        }
    private:
        int val;
};

int function()
{
    std::cout << "function call" << std::endl;
    ecs::registry reg;

    reg.register_component<integer>();

    auto e0 = reg.create_entity();
    auto e1 = reg.create_entity();
    auto e2 = reg.create_entity();
    reg.emplace_component<integer, int>(e0, 100);
    reg.emplace_component<integer, int>(e1, 1);
    reg.emplace_component<integer, int>(e2, 10);

    // reg.delete_entity(e0);

    ecs::SystemContext con(reg);
    auto tpl = con.query<integer>();

    for (auto [e, var] : tpl) {
        std::cout << "entity : " << e << " has value : " << var.get() << std::endl;
        var.set(300);
    }
    reg.delete_entity(e0);
    e0 = reg.create_entity();
    auto e3 = reg.create_entity();
    reg.emplace_component<integer, int>(e0, 100);
    reg.emplace_component<integer, int>(e3, 100);
    for (auto [e, var] :  con.query<integer>()) {
        std::cout << "entity : " << e << " has value : " << var.get() << std::endl;
        // var.set(300);
    }
    return 0;
}

ecs::SystemContext::SystemContext(ecs::registry &reg):
    _registry(reg)
{}
