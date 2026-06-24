#pragma once

#include "Object.hpp"

class Actor;

class Component : public Object
{
    public:
        virtual ~Component() = default;
        Actor *get_owner() const;
        bool is_enabled() const;
        void set_enabled(bool value);
        
        void begin_to_play() override;
        void tick(float deltaTime) override;

    protected:

        friend Actor;

    private:
        Actor *owner = nullptr;
        bool enabled = true;
};
