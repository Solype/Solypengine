#pragma once



namespace ecs {
    class SystemContext;

    class ISystem
    {
        public:
        ~ISystem() = default;
        
        virtual void run(float deltatime, SystemContext &syscon) = 0;
    };
}