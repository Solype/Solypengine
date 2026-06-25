
#include "primitives/Actor.hpp"

extern std::function<size_t(void)> whoami;

template <typename T, typename... Args>
std::unique_ptr<T> create_actor(Args&&... args);

template <typename T, typename... Args>
T* create_component(Actor* owner, Args&&... args);

#include "Common.tpp"
