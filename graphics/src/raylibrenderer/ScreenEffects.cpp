#include "graphics/raylibrenderer/ScreenEffects.hpp"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

namespace renderer {

namespace {

void set(Shader const &shader, char const *name, float value)
{
    SetShaderValue(shader, GetShaderLocation(shader, name), &value, SHADER_UNIFORM_FLOAT);
}
void set(Shader const &shader, char const *name, glm::vec2 value)
{
    SetShaderValue(shader, GetShaderLocation(shader, name), &value, SHADER_UNIFORM_VEC2);
}
void set(Shader const &shader, char const *name, glm::vec3 value)
{
    SetShaderValue(shader, GetShaderLocation(shader, name), &value, SHADER_UNIFORM_VEC3);
}
void set(Shader const &shader, char const *name, Texture2D const &texture)
{
    SetShaderValueTexture(shader, GetShaderLocation(shader, name), texture);
}
glm::vec3 rgb(Color const &color) { return { color.r(), color.g(), color.b() }; }

// The whole of `source` over the whole target, through the current shader.
void cover(Texture2D const &source, float width, float height)
{
    // Render textures are upside down.
    DrawTexturePro(source, { 0.0f, 0.0f, static_cast<float>(source.width), -static_cast<float>(source.height) },
        { 0.0f, 0.0f, width, height }, { 0.0f, 0.0f }, 0.0f, ::WHITE);
}

}

void ScreenEffects::init(ShaderLibrary const &library)
{
    _sky = library.load_screen_shader("sky.fs");
    _occlusion = library.load_screen_shader("occlusion.fs");
    _post = library.load_screen_shader("post.fs");
}

void ScreenEffects::shutdown()
{
    release_targets();
    for (Shader *shader : { &_sky, &_occlusion, &_post }) {
        if (shader->id != 0)
            UnloadShader(*shader);
        *shader = Shader{};
    }
}

void ScreenEffects::release_targets()
{
    if (_world.id != 0) {
        rlUnloadTexture(_world.texture.id);
        rlUnloadTexture(_world.depth.id);
        rlUnloadFramebuffer(_world.id);
    }
    if (_hidden.id != 0)
        UnloadRenderTexture(_hidden);
    _world = RenderTexture2D{};
    _hidden = RenderTexture2D{};
}

bool ScreenEffects::ensure_targets(int width, int height)
{
    if (width <= 0 || height <= 0)
        return false;
    if (_world.id != 0 && _world.texture.width == width && _world.texture.height == height)
        return true;
    release_targets();

    // As LoadRenderTexture, with a depth that can be read.
    RenderTexture2D target{};
    target.id = rlLoadFramebuffer();
    if (target.id == 0)
        return false;
    rlEnableFramebuffer(target.id);
    target.texture = { rlLoadTexture(nullptr, width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1), width, height, 1,
        PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    target.depth = { rlLoadTextureDepth(width, height, false), width, height, 1, 19 };
    rlFramebufferAttach(target.id, target.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    bool const complete = rlFramebufferComplete(target.id);
    rlDisableFramebuffer();
    _world = target;
    _hidden = LoadRenderTexture(std::max(width / 2, 1), std::max(height / 2, 1));
    if (!complete || _hidden.id == 0) {
        TraceLog(LOG_WARNING, "EFFECTS: no render texture - the world is drawn without them");
        release_targets();
        UnloadShader(_post);
        _post = Shader{};
        return false;
    }
    SetTextureFilter(_world.texture, TEXTURE_FILTER_BILINEAR);
    for (Texture2D const &texture : { _world.texture, _world.depth, _hidden.texture })
        SetTextureWrap(texture, TEXTURE_WRAP_CLAMP);
    return true;
}

bool ScreenEffects::begin(Environment const &environment, ::Color clear)
{
    bool const wanted = environment.antialias || environment.ambient_occlusion > 0.0f || environment.vignette > 0.0f || environment.monochrome > 0.0f;
    if (!wanted || _post.id == 0 || !ensure_targets(GetRenderWidth(), GetRenderHeight()))
        return false;
    BeginTextureMode(_world);
    ClearBackground(clear);
    return true;
}

void ScreenEffects::draw_sky(Environment const &environment, SceneUniforms const &scene, CameraView const &view)
{
    if (!environment.sky || _sky.id == 0)
        return;
    float const half = std::tan(glm::radians(view.fov) * 0.5f);
    float const aspect = view.height > 0.0f ? view.width / view.height : 1.0f;
    glm::vec3 sun{ 0.0f, -1.0f, 0.0f };
    glm::vec3 sun_color{ 0.0f };
    for (SceneUniforms::Light const &light : scene.lights)
        if (light.type == SceneUniforms::LightType::Directional) {
            sun = -glm::normalize(glm::vec3{ light.direction.x, light.direction.y, light.direction.z });
            sun_color = { light.color.x, light.color.y, light.color.z };
            sun_color /= std::max({ sun_color.r, sun_color.g, sun_color.b, 1.0f });
            break;
        }
    set(_sky, "viewForward", view.forward);
    set(_sky, "viewRight", view.right * half * aspect);
    set(_sky, "viewUp", view.up * half);
    set(_sky, "horizonColor", rgb(environment.fog_color));
    set(_sky, "skyColor", rgb(environment.sky_color));
    set(_sky, "sunDirection", sun);
    set(_sky, "sunColor", sun_color);
    set(_sky, "cloudColor", rgb(environment.cloud_color));
    set(_sky, "time", scene.time);

    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    BeginShaderMode(_sky);
    // From the bottom: what the shader takes as up.
    rlSetTexture(rlGetTextureIdDefault());
    float const width = static_cast<float>(GetScreenWidth());
    float const height = static_cast<float>(GetScreenHeight());
    float const w = rlGetActiveFramebuffer() != 0 ? static_cast<float>(_world.texture.width) : width;
    float const h = rlGetActiveFramebuffer() != 0 ? static_cast<float>(_world.texture.height) : height;
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlTexCoord2f(0.0f, 1.0f);
    rlVertex2f(0.0f, 0.0f);
    rlTexCoord2f(0.0f, 0.0f);
    rlVertex2f(0.0f, h);
    rlTexCoord2f(1.0f, 0.0f);
    rlVertex2f(w, h);
    rlTexCoord2f(1.0f, 1.0f);
    rlVertex2f(w, 0.0f);
    rlEnd();
    rlSetTexture(0);
    EndShaderMode();
    rlEnableDepthMask();
}

void ScreenEffects::finish(Environment const &environment, CameraView const &view)
{
    EndTextureMode();
    glm::vec2 const planes{ view.near_plane, view.far_plane };
    bool const occlusion = environment.ambient_occlusion > 0.0f && _occlusion.id != 0;
    if (occlusion) {
        float const half = std::tan(glm::radians(view.fov) * 0.5f);
        BeginTextureMode(_hidden);
        BeginShaderMode(_occlusion);
        set(_occlusion, "halfSize", glm::vec2(half * view.width / std::max(view.height, 1.0f), half));
        set(_occlusion, "planes", planes);
        set(_occlusion, "radius", environment.occlusion_radius);
        set(_occlusion, "depthMap", _world.depth);
        cover(_world.texture, static_cast<float>(_hidden.texture.width), static_cast<float>(_hidden.texture.height));
        EndShaderMode();
        EndTextureMode();
    }
    BeginShaderMode(_post);
    set(_post, "planes", planes);
    set(_post, "occlusion", occlusion ? environment.ambient_occlusion : 0.0f);
    set(_post, "vignette", environment.vignette);
    set(_post, "monochrome", environment.monochrome);
    if (environment.monochrome > 0.0f) {
        set(_post, "tint", rgb(environment.tint));
        set(_post, "grain", environment.grain);
        set(_post, "time", static_cast<float>(GetTime()));
    }
    set(_post, "smoothing", environment.antialias ? 1.0f : 0.0f);
    set(_post, "fog", environment.fog ? glm::vec2(environment.fog_start, environment.fog_end) : glm::vec2(view.far_plane * 0.5f, view.far_plane));
    set(_post, "depthMap", _world.depth);
    if (occlusion)
        set(_post, "occlusionMap", _hidden.texture);
    rlDisableColorBlend();
    cover(_world.texture, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()));
    EndShaderMode();
    rlEnableColorBlend();
}

}
