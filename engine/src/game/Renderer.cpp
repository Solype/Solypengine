#include "private/game/Renderer.hpp"
#include <raylib.h>
#include <cstdio>

void Renderer::remove_render(size_t id)
{
    auto it = screen.find(id);

    if (it == screen.end()) {
        return;
    }
    screen.erase(id);
    unused_id.emplace(id);
}

void Renderer::set_hidden(size_t id, bool new_hidden)
{
    auto it = screen.find(id);

    if (it == screen.end()) {
        return;
    }
    it->second.hidden = new_hidden;
}

size_t Renderer::register_to_render(std::function<void(void)> render)
{
    size_t id;

    if (unused_id.empty()) {
        id = last_id;
        last_id += 1;
    } else {
        id = *unused_id.begin();
        unused_id.erase(id);
    }
    screen.emplace(id, RenderAsset{
        .hidden = false,
        .render = render,
    });
    return id;
}

void Renderer::render(void) const
{
    BeginDrawing();
    ClearBackground(BLACK);
    for (auto it : screen) {
        if (!it.second.hidden) {
            it.second.render();
        }
    }
    EndDrawing();
}

std::function<Renderer *()>getRenderer;
