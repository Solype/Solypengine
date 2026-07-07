
#include "primitives/Actor.hpp"
#include "World.hpp"

extern std::function<size_t(void)> whoami;
extern std::function<World *(void)> getWorld;
extern std::function<void(void)> Quit;

template <typename T, typename... Args>
T* create_component(Actor* owner, Args&&... args);

#include "EngineAPI.tpp"
