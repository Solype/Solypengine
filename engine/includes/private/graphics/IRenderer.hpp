#pragma once

#include <functional>
#include <map>
#include <unordered_set>

class Renderer
{
    public:
        ~Renderer() = default;

        void render(void) const;

        void set_hidden(size_t id, bool new_hidden);
        void remove_render(size_t);

    private:
        std::unordered_set<size_t> unused_id;
        size_t last_id = 0;
};

extern std::function<Renderer *(void)> getRenderer;
