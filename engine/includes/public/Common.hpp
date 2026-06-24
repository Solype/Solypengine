
#include "primitives/Actor.hpp"

bool is_server();

template <typename T, typename... Args>
std::unique_ptr<T> create_actor(Args&&... args);

template <typename T, typename... Args>
T* create_component(Actor* owner, Args&&... args);

#include "Common.tpp"
