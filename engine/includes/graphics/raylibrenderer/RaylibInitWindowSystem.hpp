#pragma once

#include "ecs/ISystem.hpp"
#include <string>

namespace renderer {

class RaylibRenderer;

class RaylibInitWindowSystem : public ecs::ISystem {
public:
    RaylibInitWindowSystem(RaylibRenderer const& renderer, int width, int height, std::string title);

    void run(float dt, ecs::SystemContext& sys_con, ecs::Command& command) override;
    std::unordered_set<std::type_index> get_dependencies() override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Startup; }

private:
    RaylibRenderer const& _renderer;
    int _width;
    int _height;
    std::string _title;
};

}
