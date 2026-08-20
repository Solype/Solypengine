#include <GameInterface.hpp>
#include <ISystem.hpp>
#include <memory>


extern "C"
std::unique_ptr<GameInterface> starter()
{
    return std::make_unique<GameInterface>();
}

class MySys : public ecs::ISystem
{
    void run(float deltatime, ecs::SystemContext &syscon, ecs::Command &command) override
    {
        printf("bonjour !\n");
    }
};
