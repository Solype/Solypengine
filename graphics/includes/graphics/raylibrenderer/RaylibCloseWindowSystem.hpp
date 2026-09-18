#pragma once

#include "ecs/ISystem.hpp"

namespace renderer {

class RaylibRenderer;

class RaylibCloseWindowSystem : public ecs::ISystem {
public:
    explicit RaylibCloseWindowSystem(RaylibRenderer const& renderer);

    void run(float dt, ecs::SystemContext& sys_con, ecs::Command& command) override;
    std::unordered_set<std::type_index> get_dependencies() override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Shutdown; }

private:
    RaylibRenderer const& _renderer;
};

}
