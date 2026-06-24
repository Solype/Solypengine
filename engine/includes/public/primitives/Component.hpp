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

    protected:
        void tick(float deltaTime) override;
        void begin_to_play() override;

        friend Actor;

    private:
        Actor *owner = nullptr;
        bool enabled = true;
};
