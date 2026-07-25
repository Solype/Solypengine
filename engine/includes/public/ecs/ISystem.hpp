#pragma once

#include "SystemContext.hpp"


namespace ecs {

    class ISystem
    {
        public:
        ~ISystem() = default;
        
        virtual void run(float deltatime, SystemContext &syscon) = 0;
    };
}