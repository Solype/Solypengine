#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/raylibrenderer/RaylibInitWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibCloseWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibInputSystem.hpp"
#include "graphics/raylibrenderer/RaylibAudioSystem.hpp"
#include "graphics/raylibrenderer/RaylibLoadAssetsSystem.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>

namespace renderer {

namespace {

// raylib bakes glTF and M3D animations at one frame per 17ms (its
// GLTF_ANIMDELAY / M3D_ANIMDELAY), so this turns SkeletalAnimation::time
// into a frame index for those. IQM clips come through at whatever rate
// they were exported with (raylib doesn't expose it) — usually close.
constexpr float kAnimationFramesPerSecond = 1000.0f / 17.0f;

// GPU skinning, adapted from raylib's own examples/models skinning shader
// (GLSL 330, matching the GRAPHICS_API_OPENGL_33 build): the attribute and
// uniform names are the ones rlgl binds by default, so DrawMesh uploads
// the mesh's boneMatrices on its own.
constexpr const char *kSkinningVertexShader = R"(#version 330
#define MAX_BONE_NUM 128
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;
uniform mat4 mvp;
uniform mat4 boneMatrices[MAX_BONE_NUM];
out vec2 fragTexCoord;
out vec4 fragColor;
void main()
{
    vec4 skinned =
        vertexBoneWeights.x*(boneMatrices[int(vertexBoneIds.x)]*vec4(vertexPosition, 1.0)) +
        vertexBoneWeights.y*(boneMatrices[int(vertexBoneIds.y)]*vec4(vertexPosition, 1.0)) +
        vertexBoneWeights.z*(boneMatrices[int(vertexBoneIds.z)]*vec4(vertexPosition, 1.0)) +
        vertexBoneWeights.w*(boneMatrices[int(vertexBoneIds.w)]*vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp*skinned;
}
)";

constexpr const char *kSkinningFragmentShader = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
void main()
{
    finalColor = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
}
)";

}

RaylibRenderer::~RaylibRenderer()
{
    // Normally a no-op: close_window already released everything while
    // the context still existed. Only matters if the window never closed
    // through the Shutdown phase.
    unload_all();
}

void RaylibRenderer::load_assets(std::vector<std::pair<AssetId, assets::AssetVariant>> const& pending)
{
    // Incremental: loads exactly what AssetStore::take_pending() handed
    // over, not the whole store — called every Graphics frame, so it must
    // never touch already-loaded, possibly-in-use entries (a sound
    // mid-playback, a texture mid-draw).
    for (auto const& [id, variant] : pending)
    {
        std::visit([this, id](auto const& asset)
        {
            using T = std::decay_t<decltype(asset)>;

            if constexpr (std::is_same_v<T, assets::TextureAsset>)
            {
                _textures.emplace(id, LoadTexture(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::FontAsset>)
            {
                _fonts.emplace(id, LoadFont(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::SoundAsset>)
            {
                _sounds.emplace(id, LoadSound(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::MusicAsset>)
            {
                _musics.emplace(id, LoadMusicStream(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::ShaderAsset>)
            {
                _shaders.emplace(id, LoadShader(
                    asset.get_vertex_path().c_str(),
                    asset.get_fragment_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::ModelAsset>)
            {
                load_model(id, asset.get_path());
            }
        }, variant);
    }
}

void RaylibRenderer::load_model(AssetId id, std::string const& path)
{
    LoadedModel loaded;
    loaded.model = LoadModel(path.c_str());
    if (!IsModelValid(loaded.model)) {
        TraceLog(LOG_WARNING, "MODEL: [%s] failed to load, entities using it won't be drawn", path.c_str());
        UnloadModel(loaded.model);
        return;
    }

    for (int m = 0; m < loaded.model.meshCount; ++m) {
        if (loaded.model.meshes[m].boneCount > 0 && loaded.model.meshes[m].boneMatrices != nullptr)
            loaded.skinned = true;
    }

    // Static files just come back with no animations — nothing to special-
    // case. Skinned files without animations still get the skinning
    // shader, and draw in their bind pose.
    loaded.animations = LoadModelAnimations(path.c_str(), &loaded.animation_count);

    if (loaded.skinned && _gpu_skinning) {
        for (int i = 0; i < loaded.model.materialCount; ++i)
            loaded.model.materials[i].shader = _skinning_shader;
    }

    BoundingBox box = GetModelBoundingBox(loaded.model);
    loaded.radius = std::max(box.max.x - box.min.x, box.max.z - box.min.z) * 0.5f;

    _models[id] = loaded;
}

float RaylibRenderer::model_radius(AssetId id) const
{
    auto it = _models.find(id);
    return it != _models.end() ? it->second.radius : 0.0f;
}

void RaylibRenderer::draw_model(AssetId id, Matrix const& transform, ::Color tint, int clip, float time, bool looping) const
{
    auto it = _models.find(id);
    if (it == _models.end())
        return;
    LoadedModel const& loaded = it->second;

    // Shallow copy: same meshes, materials and bone-matrix buffers as the
    // stored Model — only its own transform field differs, so setting it
    // here doesn't leak into the next entity drawing this same asset.
    Model model = loaded.model;
    model.transform = transform;

    if (loaded.skinned) {
        bool posed = false;
        if (clip >= 0 && clip < loaded.animation_count) {
            ModelAnimation const& anim = loaded.animations[clip];
            if (anim.frameCount > 0 && IsModelAnimationValid(model, anim)) {
                int frame = static_cast<int>(time * kAnimationFramesPerSecond);
                frame = looping
                    ? ((frame % anim.frameCount) + anim.frameCount) % anim.frameCount
                    : std::clamp(frame, 0, anim.frameCount - 1);

                if (_gpu_skinning)
                    UpdateModelAnimationBones(model, anim, frame);
                else
                    UpdateModelAnimation(model, anim, frame);
                posed = true;
            }
        }

        // The bone matrices are shared by every entity using this asset,
        // so an unanimated one must reset them rather than inherit
        // whatever pose the previous draw left behind. Identity == bind
        // pose (raylib stores bind-inverse * pose). On the CPU-skinning
        // fallback the vertex buffer itself still holds the last pose, so
        // an unanimated entity sharing an animated asset shows it —
        // accepted for a fallback path.
        if (!posed) {
            for (int m = 0; m < model.meshCount; ++m) {
                for (int b = 0; b < model.meshes[m].boneCount; ++b)
                    model.meshes[m].boneMatrices[b] = MatrixIdentity();
            }
        }
    }

    DrawModel(model, { 0.0f, 0.0f, 0.0f }, 1.0f, tint);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_init_window_system() const
{
    return std::make_unique<RaylibInitWindowSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_close_window_system()
{
    return std::make_unique<RaylibCloseWindowSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_render_system() const
{
    return std::make_unique<RaylibRenderSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_input_system() const
{
    return std::make_unique<RaylibInputSystem>();
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_audio_system() const
{
    return std::make_unique<RaylibAudioSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_load_assets_system()
{
    return std::make_unique<RaylibLoadAssetsSystem>(*this);
}

const Texture2D* RaylibRenderer::get_texture(AssetId id) const
{
    auto it = _textures.find(id);
    return it != _textures.end() ? &it->second : nullptr;
}

const Font* RaylibRenderer::get_font(AssetId id) const
{
    auto it = _fonts.find(id);
    return it != _fonts.end() ? &it->second : nullptr;
}

const Sound* RaylibRenderer::get_sound(AssetId id) const
{
    auto it = _sounds.find(id);
    return it != _sounds.end() ? &it->second : nullptr;
}

const Music* RaylibRenderer::get_music(AssetId id) const
{
    auto it = _musics.find(id);
    return it != _musics.end() ? &it->second : nullptr;
}

void RaylibRenderer::unload_all()
{
    for (auto& [id, tex] : _textures) UnloadTexture(tex);
    for (auto& [id, font] : _fonts) UnloadFont(font);
    for (auto& [id, sound] : _sounds) UnloadSound(sound);
    for (auto& [id, music] : _musics) UnloadMusicStream(music);
    for (auto& [id, shader] : _shaders) UnloadShader(shader);
    for (auto& [id, loaded] : _models) {
        // UnloadModel frees meshes and material maps but leaves shaders
        // alone (they may be shared) — _skinning_shader is released on
        // its own, in close_window.
        UnloadModel(loaded.model);
        UnloadModelAnimations(loaded.animations, loaded.animation_count);
    }

    _textures.clear();
    _fonts.clear();
    _sounds.clear();
    _musics.clear();
    _shaders.clear();
    _models.clear();
}

void RaylibRenderer::init_window(int width, int height, const std::string& title) const
{
    InitWindow(width, height, title.c_str());
    InitAudioDevice();

    // 8x8 is plenty for the small, distant spheres this draws (bullets
    // seen from a chase camera) — and it's a one-time GPU upload, so
    // tessellation no longer costs anything per frame anyway.
    _sphere_mesh = GenMeshSphere(1.0f, 8, 8);
    _mesh_material = LoadMaterialDefault();
    _meshes_loaded = true;

    // On a compile/link failure raylib hands back its default shader
    // instead (with a warning in the log) — that's the signal to fall
    // back to CPU skinning.
    _skinning_shader = LoadShaderFromMemory(kSkinningVertexShader, kSkinningFragmentShader);
    _gpu_skinning = _skinning_shader.id != rlGetShaderIdDefault();
}

void RaylibRenderer::set_close_on_escape(bool enabled) const
{
    SetExitKey(enabled ? KEY_ESCAPE : KEY_NULL);
}

void RaylibRenderer::draw_sphere(Vector3 center, float radius, ::Color color) const
{
    if (!_meshes_loaded)
        return;

    // DrawMesh takes the Material by value, but its maps array is shared
    // — setting the color here is what this draw call uses. Safe: only
    // ever called from the render thread, one draw at a time.
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    Matrix transform = MatrixMultiply(
        MatrixScale(radius, radius, radius),
        MatrixTranslate(center.x, center.y, center.z));
    DrawMesh(_sphere_mesh, _mesh_material, transform);
}

void RaylibRenderer::set_cursor_mode(WindowInfo::CursorMode mode) const
{
    switch (mode) {
        case WindowInfo::CursorMode::Visible: EnableCursor(); break;
        case WindowInfo::CursorMode::Hidden:  HideCursor(); break;
        case WindowInfo::CursorMode::Locked:  DisableCursor(); break;
    }
}

void RaylibRenderer::close_window()
{
    unload_all();
    if (_meshes_loaded) {
        UnloadMesh(_sphere_mesh);
        UnloadMaterial(_mesh_material);
        _meshes_loaded = false;
    }
    if (_gpu_skinning) {
        UnloadShader(_skinning_shader);
        _gpu_skinning = false;
    }
    CloseAudioDevice();
    CloseWindow();
}

bool RaylibRenderer::should_close() const
{
    return WindowShouldClose();
}

} // namespace renderer
