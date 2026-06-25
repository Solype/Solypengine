
#include "primitives/Actor.hpp"
#include "World.hpp"

extern std::function<size_t(void)> whoami;
extern std::function<World *(void)> getWorld;

template <typename T, typename... Args>
T* create_component(Actor* owner, Args&&... args);

#include "Common.tpp"
