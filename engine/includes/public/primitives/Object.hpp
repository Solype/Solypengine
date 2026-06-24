#pragma once

class Object
{
    public:
        Object(Object&&) = default;
        Object() = default;
        virtual ~Object() = default;

        Object(const Object&) = delete;
        Object& operator=(const Object&) = delete;

        virtual void begin_to_play() = 0;
        virtual void tick(float deltaTime) = 0;

    protected:
        bool has_authority(void) const;


    private:
        int authority;
};
