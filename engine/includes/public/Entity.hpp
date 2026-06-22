#pragma once

class Entity
{
    public:
        Entity(Entity&&) = default;
        virtual ~Entity() = default;

        virtual void tick(float deltaTime) = 0;
        virtual void begin_to_play() = 0;

        bool has_authority(void);

    private:
        int authority;
};
