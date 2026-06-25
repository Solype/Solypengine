#pragma once

#include <functional>
#include <map>
#include <unordered_set>

struct RenderAsset
{
    bool hidden = false;
    std::function<void(void)> render;
};

class Renderer
{
    public:
        ~Renderer() = default;

        void render(void) const;

        void set_hidden(size_t id, bool new_hidden);
        size_t register_to_render(std::function<void(void)> render);
        void remove_render(size_t);
    private:
        std::map<size_t, RenderAsset> screen;
        std::unordered_set<size_t> unused_id;
        size_t last_id = 0;
};

extern std::function<Renderer *(void)> getRenderer;
