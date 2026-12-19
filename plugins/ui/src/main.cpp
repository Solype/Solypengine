#include "ecs/BaseSystem.hpp"
#include "game/PluginInterface.hpp"
#include "graphics/WindowInfo.hpp"
#include "scene/Scene.hpp"
#include "ui/Descriptions.hpp"
#include "ui/Interface.hpp"
#include "ui/Values.hpp"
#include <memory>

namespace {

// Both take the registry: neither runs along with another system.

// After the renderer's, which sends the events it reads.
class UiInputSystem : public ecs::BaseSystem<ecs::Components<>> {
public:
    explicit UiInputSystem(ecs::registry& reg) : _reg(reg) {}
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Input; }
    void execute(float, Accessor, ecs::Command&) override { _reg.resource<ui::Interface>()->input(_reg); }

private:
    ecs::registry& _reg;
};

// After the ticks, which change the values, and before the picture.
class UiLayoutSystem : public ecs::BaseSystem<ecs::Components<>> {
public:
    explicit UiLayoutSystem(ecs::registry& reg) : _reg(reg) {}
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float, Accessor, ecs::Command&) override
    {
        glm::vec2 window{ 1280.0f, 720.0f };
        if (auto info = _reg.resource<renderer::WindowInfo>(); info.is_valid())
            window = { static_cast<float>(info->width), static_cast<float>(info->height) };
        _reg.resource<ui::Interface>()->layout(_reg, window);
    }

private:
    ecs::registry& _reg;
};

struct UiPlugin : PluginInterface {
    void on_init(ecs::registry& reg) override
    {
        ui::describe_components(reg);
        reg.emplace_resource<ui::Values>();
        reg.emplace_resource<ui::Clicks>();
        reg.emplace_resource<ui::Interface>();
        reg.systems().add_system(std::make_unique<UiInputSystem>(reg));
        reg.systems().add_system(std::make_unique<UiLayoutSystem>(reg));
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<UiPlugin>();
}
