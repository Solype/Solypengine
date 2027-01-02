#include "graphics/raylibrenderer/CardClock.hpp"
#include "rlgl.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdint>

#if defined(_WIN32)
#define SOLY_GL __stdcall
#else
#define SOLY_GL
#endif

namespace renderer {

namespace {

// rlgl has nothing for these: OpenGL 3.3's own.
constexpr unsigned int kTimeElapsed = 0x88BF;
constexpr unsigned int kResult = 0x8866;
constexpr unsigned int kResultAvailable = 0x8867;

struct Calls {
    void(SOLY_GL *make)(int, unsigned int *) = nullptr;
    void(SOLY_GL *remove)(int, unsigned int const *) = nullptr;
    void(SOLY_GL *begin)(unsigned int, unsigned int) = nullptr;
    void(SOLY_GL *end)(unsigned int) = nullptr;
    void(SOLY_GL *number)(unsigned int, unsigned int, int *) = nullptr;
    void(SOLY_GL *large)(unsigned int, unsigned int, std::uint64_t *) = nullptr;
};
Calls gl;

template<typename Call>
bool find(Call &call, char const *name)
{
    call = reinterpret_cast<Call>(glfwGetProcAddress(name));
    return call != nullptr;
}

}

bool CardClock::ready()
{
    if (!_asked) {
        _asked = true;
        _able = find(gl.make, "glGenQueries") && find(gl.remove, "glDeleteQueries") && find(gl.begin, "glBeginQuery")
            && find(gl.end, "glEndQuery") && find(gl.number, "glGetQueryObjectiv") && find(gl.large, "glGetQueryObjectui64v");
        if (_able)
            gl.make(static_cast<int>(_queries.size()), _queries.data());
    }
    return _able;
}

void CardClock::start()
{
    // All of them on their way: this frame isn't measured.
    if (_running || !ready() || _waiting[_next])
        return;
    rlDrawRenderBatchActive();
    gl.begin(kTimeElapsed, _queries[_next]);
    _running = true;
}

void CardClock::stop()
{
    if (!_running)
        return;
    rlDrawRenderBatchActive();
    gl.end(kTimeElapsed);
    _running = false;
    _waiting[_next] = true;
    _next = (_next + 1) % _queries.size();
}

std::optional<float> CardClock::take()
{
    if (!_able || !_waiting[_oldest])
        return std::nullopt;
    int there = 0;
    gl.number(_queries[_oldest], kResultAvailable, &there);
    if (there == 0)
        return std::nullopt;
    std::uint64_t took = 0;
    gl.large(_queries[_oldest], kResult, &took);
    _waiting[_oldest] = false;
    _oldest = (_oldest + 1) % _queries.size();
    return static_cast<float>(static_cast<double>(took) * 1e-6);
}

void CardClock::shutdown()
{
    if (_able)
        gl.remove(static_cast<int>(_queries.size()), _queries.data());
    *this = CardClock{};
}

}
