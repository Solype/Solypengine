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
    _bloom = library.load_screen_shader("bloom.fs");
    _upscale = library.load_screen_shader("upscale.fs");
}

void ScreenEffects::shutdown()
{
    release_targets();
    for (Shader *shader : { &_sky, &_occlusion, &_post, &_bloom, &_upscale }) {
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
    if (_done.id != 0)
        UnloadRenderTexture(_done);
    _done = RenderTexture2D{};
    for (RenderTexture2D& bright : _bright) {
        if (bright.id != 0)
            UnloadRenderTexture(bright);
        bright = RenderTexture2D{};
    }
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
    for (RenderTexture2D& bright : _bright)
        bright = LoadRenderTexture(std::max(width / 8, 1), std::max(height / 8, 1));
    if (!complete || _hidden.id == 0) {
        TraceLog(LOG_WARNING, "EFFECTS: no render texture - the world is drawn without them");
        release_targets();
        UnloadShader(_post);
        _post = Shader{};
        return false;
    }
    SetTextureFilter(_world.texture, TEXTURE_FILTER_BILINEAR);
    for (RenderTexture2D const& bright : _bright)
        SetTextureFilter(bright.texture, TEXTURE_FILTER_BILINEAR);
    for (Texture2D const &texture : { _world.texture, _world.depth, _hidden.texture, _bright[0].texture, _bright[1].texture })
        SetTextureWrap(texture, TEXTURE_WRAP_CLAMP);
    return true;
}

bool ScreenEffects::begin(Environment const &environment, ::Color clear, float scale)
{
    scale = _upscale.id != 0 ? std::clamp(scale, 0.25f, 1.0f) : 1.0f;
    auto const sized = [scale](int pixels) { return static_cast<int>(std::lround(static_cast<float>(pixels) * scale)); };
    bool const wanted = scale < 1.0f || environment.antialias || environment.ambient_occlusion > 0.0f || environment.vignette > 0.0f || environment.monochrome > 0.0f
        || environment.bloom > 0.0f || environment.sun_rays > 0.0f || environment.saturation != 1.0f || environment.contrast != 1.0f;
    if (!wanted || _post.id == 0 || !ensure_targets(sized(GetRenderWidth()), sized(GetRenderHeight())))
        return false;
    if (scale < 1.0f && _done.id == 0) {
        _done = LoadRenderTexture(_world.texture.width, _world.texture.height);
        SetTextureFilter(_done.texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(_done.texture, TEXTURE_WRAP_CLAMP);
    }
    BeginTextureMode(_world);
    ClearBackground(clear);
    return true;
}

void ScreenEffects::draw_sky(Environment const &environment, SceneUniforms const &scene, CameraView const &view)
{
    _shadow_map = scene.shadow_light >= 0 ? scene.shadow_map : 0;
    _light_view_projection = scene.light_view_projection;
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
    bool const rays = environment.sun_rays > 0.0f && _shadow_map != 0 && _occlusion.id != 0;
    if (occlusion || rays) {
        float const half = std::tan(glm::radians(view.fov) * 0.5f);
        BeginTextureMode(_hidden);
        BeginShaderMode(_occlusion);
        set(_occlusion, "halfSize", glm::vec2(half * view.width / std::max(view.height, 1.0f), half));
        set(_occlusion, "planes", planes);
        set(_occlusion, "radius", occlusion ? environment.occlusion_radius : 0.0f);
        set(_occlusion, "raysReach", rays ? environment.sun_rays_reach : 0.0f);
        if (rays) {
            float const aspect = view.height > 0.0f ? view.width / view.height : 1.0f;
            set(_occlusion, "eye", view.eye);
            set(_occlusion, "viewForward", view.forward);
            set(_occlusion, "viewRight", view.right * half * aspect);
            set(_occlusion, "viewUp", view.up * half);
            SetShaderValueMatrix(_occlusion, GetShaderLocation(_occlusion, "lightViewProj"), _light_view_projection);
            set(_occlusion, "shadowMap", Texture2D{ _shadow_map, 1, 1, 1, 19 });
        }
        set(_occlusion, "depthMap", _world.depth);
        cover(_world.texture, static_cast<float>(_hidden.texture.width), static_cast<float>(_hidden.texture.height));
        EndShaderMode();
        EndTextureMode();
    }
    bool const bloom = environment.bloom > 0.0f && _bloom.id != 0 && _bright[0].id != 0 && _bright[1].id != 0;
    if (bloom) {
        glm::vec2 const texel{ 1.0f / static_cast<float>(_bright[0].texture.width), 1.0f / static_cast<float>(_bright[0].texture.height) };
        auto const pass = [&](Texture2D const& from, RenderTexture2D const& to, glm::vec2 along) {
            BeginTextureMode(to);
            BeginShaderMode(_bloom);
            set(_bloom, "along", along);
            cover(from, static_cast<float>(to.texture.width), static_cast<float>(to.texture.height));
            EndShaderMode();
            EndTextureMode();
        };
        pass(_world.texture, _bright[0], { 0.0f, 0.0f });
        pass(_bright[0].texture, _bright[1], { texel.x, 0.0f });
        pass(_bright[1].texture, _bright[0], { 0.0f, texel.y });
    }
    // All of it at the size the world was drawn, and only then at the screen's.
    bool const smaller = _done.id != 0;
    if (smaller)
        BeginTextureMode(_done);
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
    if (occlusion || rays)
        set(_post, "occlusionMap", _hidden.texture);
    set(_post, "rays", rays ? rgb(environment.sun_rays_color) * environment.sun_rays : glm::vec3(0.0f));
    set(_post, "bloom", bloom ? environment.bloom : 0.0f);
    if (bloom)
        set(_post, "bloomMap", _bright[0].texture);
    set(_post, "saturation", environment.saturation);
    set(_post, "contrast", environment.contrast);
    rlDisableColorBlend();
    cover(_world.texture, static_cast<float>(smaller ? _done.texture.width : GetScreenWidth()), static_cast<float>(smaller ? _done.texture.height : GetScreenHeight()));
    EndShaderMode();
    if (smaller) {
        EndTextureMode();
        rlDisableColorBlend();
        BeginShaderMode(_upscale);
        cover(_done.texture, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()));
        EndShaderMode();
    }
    rlEnableColorBlend();
}

}
