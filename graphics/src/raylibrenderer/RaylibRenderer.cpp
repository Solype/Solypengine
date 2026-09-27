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
#include "EmbeddedShaders.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <utility>

namespace renderer {

namespace {

// --- Mesh merging ---
// Model files commonly split one object into many meshes (one per glTF
// node/primitive) even when they share a material — raylib's example
// robot is 19 meshes over 4 materials. Each mesh is its own draw call, and
// on a skinned model each one also re-uploads every bone matrix, so
// merging meshes that share a material is a large, free win: the pixels
// drawn are identical (raylib draws every mesh of a model with the same
// transform anyway), only the call count drops.

// Every attribute buffer must be present in all of a group's meshes or in
// none, bones must match, and merged indices must still fit raylib's
// 16-bit index type. Otherwise the group is left as it was.
bool can_merge(Model const &model, std::vector<int> const &group)
{
    Mesh const &first = model.meshes[group[0]];
    if (first.vertices == nullptr)
        return false;

    auto same_presence = [&](auto field) {
        return std::all_of(group.begin(), group.end(), [&](int i) {
            return (model.meshes[i].*field == nullptr) == (first.*field == nullptr);
        });
    };
    if (!same_presence(&Mesh::vertices) || !same_presence(&Mesh::texcoords) || !same_presence(&Mesh::texcoords2)
        || !same_presence(&Mesh::normals) || !same_presence(&Mesh::tangents) || !same_presence(&Mesh::colors)
        || !same_presence(&Mesh::indices) || !same_presence(&Mesh::animVertices) || !same_presence(&Mesh::animNormals)
        || !same_presence(&Mesh::boneIds) || !same_presence(&Mesh::boneWeights) || !same_presence(&Mesh::boneMatrices))
        return false;

    long total_vertices = 0;
    for (int i : group) {
        if (model.meshes[i].boneCount != first.boneCount)
            return false;
        total_vertices += model.meshes[i].vertexCount;
    }
    return first.indices == nullptr || total_vertices <= std::numeric_limits<unsigned short>::max() + 1L;
}

// Concatenates one per-vertex attribute across the group, in group order
// (allocated with MemAlloc, since UnloadMesh frees it with raylib's free).
template <typename T>
T *concat_attribute(Model const &model, std::vector<int> const &group, T *Mesh::*field, int components)
{
    if (model.meshes[group[0]].*field == nullptr)
        return nullptr;

    std::size_t total = 0;
    for (int i : group)
        total += static_cast<std::size_t>(model.meshes[i].vertexCount) * components;

    T *out = static_cast<T *>(MemAlloc(static_cast<unsigned int>(total * sizeof(T))));
    std::size_t offset = 0;
    for (int i : group) {
        std::size_t const count = static_cast<std::size_t>(model.meshes[i].vertexCount) * components;
        std::memcpy(out + offset, model.meshes[i].*field, count * sizeof(T));
        offset += count;
    }
    return out;
}

Mesh merge_group(Model const &model, std::vector<int> const &group)
{
    Mesh const &first = model.meshes[group[0]];
    Mesh merged{};

    for (int i : group) {
        merged.vertexCount += model.meshes[i].vertexCount;
        merged.triangleCount += model.meshes[i].triangleCount;
    }

    merged.vertices = concat_attribute(model, group, &Mesh::vertices, 3);
    merged.texcoords = concat_attribute(model, group, &Mesh::texcoords, 2);
    merged.texcoords2 = concat_attribute(model, group, &Mesh::texcoords2, 2);
    merged.normals = concat_attribute(model, group, &Mesh::normals, 3);
    merged.tangents = concat_attribute(model, group, &Mesh::tangents, 4);
    merged.colors = concat_attribute(model, group, &Mesh::colors, 4);
    merged.animVertices = concat_attribute(model, group, &Mesh::animVertices, 3);
    merged.animNormals = concat_attribute(model, group, &Mesh::animNormals, 3);
    merged.boneIds = concat_attribute(model, group, &Mesh::boneIds, 4);
    merged.boneWeights = concat_attribute(model, group, &Mesh::boneWeights, 4);

    if (first.indices != nullptr) {
        merged.indices = static_cast<unsigned short *>(
            MemAlloc(static_cast<unsigned int>(merged.triangleCount * 3 * sizeof(unsigned short))));
        std::size_t out = 0;
        unsigned int base = 0;
        for (int i : group) {
            Mesh const &mesh = model.meshes[i];
            for (int k = 0; k < mesh.triangleCount * 3; ++k)
                merged.indices[out++] = static_cast<unsigned short>(mesh.indices[k] + base);
            base += static_cast<unsigned int>(mesh.vertexCount);
        }
    }

    if (first.boneMatrices != nullptr) {
        merged.boneCount = first.boneCount;
        merged.boneMatrices = static_cast<Matrix *>(MemAlloc(static_cast<unsigned int>(merged.boneCount * sizeof(Matrix))));
        for (int b = 0; b < merged.boneCount; ++b)
            merged.boneMatrices[b] = MatrixIdentity();
    }

    // Skinned meshes may be re-skinned on the CPU (fallback path), which
    // rewrites their vertex buffer.
    UploadMesh(&merged, merged.animVertices != nullptr);
    return merged;
}

void merge_meshes_by_material(Model &model)
{
    std::map<int, std::vector<int>> groups;
    for (int i = 0; i < model.meshCount; ++i)
        groups[model.meshMaterial[i]].push_back(i);
    if (static_cast<int>(groups.size()) == model.meshCount)
        return;

    std::vector<Mesh> meshes;
    std::vector<int> materials;
    for (auto const &[material, group] : groups) {
        if (group.size() > 1 && can_merge(model, group)) {
            meshes.push_back(merge_group(model, group));
            materials.push_back(material);
            for (int i : group)
                UnloadMesh(model.meshes[i]);
        } else {
            for (int i : group) {
                meshes.push_back(model.meshes[i]);
                materials.push_back(material);
            }
        }
    }

    // Same allocator raylib's UnloadModel frees these with.
    MemFree(model.meshes);
    MemFree(model.meshMaterial);
    model.meshCount = static_cast<int>(meshes.size());
    model.meshes = static_cast<Mesh *>(MemAlloc(static_cast<unsigned int>(meshes.size() * sizeof(Mesh))));
    model.meshMaterial = static_cast<int *>(MemAlloc(static_cast<unsigned int>(materials.size() * sizeof(int))));
    std::copy(meshes.begin(), meshes.end(), model.meshes);
    std::copy(materials.begin(), materials.end(), model.meshMaterial);
}

// One bone's skinning matrix (bind-pose inverse, then the animated pose)
// for one frame — the exact math of raylib's UpdateModelAnimationBones,
// which however redoes it for every mesh of the model on every call.
Matrix bone_matrix(Model const &model, ModelAnimation const &anim, int frame, int bone)
{
    ::Transform const &in = model.bindPose[bone];
    ::Transform const &out = anim.framePoses[frame][bone];

    Quaternion const inv_rotation = QuaternionInvert(in.rotation);
    Vector3 const inv_translation = Vector3RotateByQuaternion(Vector3Negate(in.translation), inv_rotation);
    Vector3 const inv_scale = Vector3Divide(Vector3{ 1.0f, 1.0f, 1.0f }, in.scale);

    Vector3 const translation = Vector3Add(
        Vector3RotateByQuaternion(Vector3Multiply(out.scale, inv_translation), out.rotation), out.translation);
    Quaternion const rotation = QuaternionMultiply(out.rotation, inv_rotation);
    Vector3 const scale = Vector3Multiply(out.scale, inv_scale);

    return MatrixMultiply(MatrixMultiply(
        QuaternionToMatrix(rotation),
        MatrixTranslate(translation.x, translation.y, translation.z)),
        MatrixScale(scale.x, scale.y, scale.z));
}

// raylib bakes glTF and M3D animations at one frame per 17ms (its
// GLTF_ANIMDELAY / M3D_ANIMDELAY), so this turns SkeletalAnimation::time
// into a frame index for those. IQM clips come through at whatever rate
// they were exported with (raylib doesn't expose it) — usually close.
constexpr float kAnimationFramesPerSecond = 1000.0f / 17.0f;

// Where the lit shader's files live: the source tree in Debug builds (so
// edits there are hot-reloaded), the copy shipped next to the renderer in
// Release — see graphics/CMakeLists.txt.
constexpr const char *kShaderDir = SOLYPENGINE_SHADER_DIR;

// How often the shader files are checked for changes (hot reload).
constexpr double kShaderCheckInterval = 0.5;

std::string const lit_vertex_path = std::string(kShaderDir) + "/lit.vs";
std::string const lit_fragment_path = std::string(kShaderDir) + "/lit.fs";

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

    int const meshes_in_file = loaded.model.meshCount;
    merge_meshes_by_material(loaded.model);
    TraceLog(LOG_INFO, "MODEL: [%s] %d meshes merged into %d (one per material where possible)",
        path.c_str(), meshes_in_file, loaded.model.meshCount);

    loaded.own_bone_matrices.resize(static_cast<std::size_t>(loaded.model.meshCount), nullptr);
    for (int m = 0; m < loaded.model.meshCount; ++m) {
        Mesh const &mesh = loaded.model.meshes[m];
        loaded.own_bone_matrices[static_cast<std::size_t>(m)] = mesh.boneMatrices;
        if (mesh.boneCount > 0 && mesh.boneMatrices != nullptr) {
            loaded.skinned = true;
            loaded.bone_count = mesh.boneCount;
        }
    }

    // Static files just come back with no animations — nothing to special-
    // case. Skinned files without animations still get the skinning
    // shader, and draw in their bind pose.
    loaded.animations = LoadModelAnimations(path.c_str(), &loaded.animation_count);

    // Every model is lit, skinned or not (useSkinning picks per draw).
    if (_lit) {
        for (int i = 0; i < loaded.model.materialCount; ++i)
            loaded.model.materials[i].shader = _lit_shader;
    }

    if (loaded.skinned && _lit) {

        // Pose every frame of every clip up front. Memory: frames x bones
        // x 64 bytes — ~3.2 MB for the example robot's 14 clips, 43 bones.
        std::size_t const bones = static_cast<std::size_t>(loaded.bone_count);
        loaded.bind_pose.assign(bones, MatrixIdentity());
        loaded.clip_first_frame.assign(static_cast<std::size_t>(loaded.animation_count), -1);
        std::size_t total_frames = 0;
        for (int c = 0; c < loaded.animation_count; ++c)
            total_frames += static_cast<std::size_t>(std::max(loaded.animations[c].frameCount, 0));
        loaded.pose_cache.reserve(total_frames * bones);
        int frames_so_far = 0;
        for (int c = 0; c < loaded.animation_count; ++c) {
            ModelAnimation const &anim = loaded.animations[c];
            if (anim.frameCount <= 0 || !IsModelAnimationValid(loaded.model, anim))
                continue;
            loaded.clip_first_frame[static_cast<std::size_t>(c)] = frames_so_far;
            for (int f = 0; f < anim.frameCount; ++f) {
                for (int b = 0; b < loaded.bone_count; ++b)
                    loaded.pose_cache.push_back(bone_matrix(loaded.model, anim, f, b));
            }
            frames_so_far += anim.frameCount;
        }
    }

    BoundingBox box = GetModelBoundingBox(loaded.model);
    loaded.radius = std::max(box.max.x - box.min.x, box.max.z - box.min.z) * 0.5f;

    _models[id] = std::move(loaded);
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
        auto frame_of = [&](ModelAnimation const &anim) {
            int const frame = static_cast<int>(time * kAnimationFramesPerSecond);
            return looping
                ? ((frame % anim.frameCount) + anim.frameCount) % anim.frameCount
                : std::clamp(frame, 0, anim.frameCount - 1);
        };
        bool const has_clip = clip >= 0 && clip < loaded.animation_count;

        if (_lit) {
            // The meshes are shared by every entity using this asset, so
            // they're repointed on every draw — at a precomputed frame, or
            // at the bind pose (identity, since raylib stores bind-inverse *
            // pose) for an unanimated entity. DrawMesh only reads them.
            Matrix const *pose = loaded.bind_pose.data();
            if (has_clip && loaded.clip_first_frame[static_cast<std::size_t>(clip)] >= 0) {
                int const first = loaded.clip_first_frame[static_cast<std::size_t>(clip)];
                int const frame = frame_of(loaded.animations[clip]);
                pose = &loaded.pose_cache[static_cast<std::size_t>(first + frame) * static_cast<std::size_t>(loaded.bone_count)];
            }
            for (int m = 0; m < model.meshCount; ++m) {
                if (loaded.own_bone_matrices[static_cast<std::size_t>(m)] != nullptr)
                    model.meshes[m].boneMatrices = const_cast<Matrix *>(pose);
            }
        } else {
            // CPU-skinning fallback: re-skins the shared vertex buffer per
            // draw. An unanimated entity sharing an animated asset shows
            // whatever pose the last draw left — accepted for a fallback.
            if (has_clip) {
                ModelAnimation const &anim = loaded.animations[clip];
                if (anim.frameCount > 0 && IsModelAnimationValid(model, anim))
                    UpdateModelAnimation(model, anim, frame_of(anim));
            }
        }
    }

    set_use_skinning(loaded.skinned);
    set_checker(0.0f, ::WHITE);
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
        // Draws repoint boneMatrices into pose_cache/bind_pose; UnloadMesh
        // frees whatever it points to, so hand it back its own arrays.
        for (int m = 0; m < loaded.model.meshCount; ++m)
            loaded.model.meshes[m].boneMatrices = loaded.own_bone_matrices[static_cast<std::size_t>(m)];
        // UnloadModel frees meshes and material maps but leaves shaders
        // alone (they may be shared) — _lit_shader is released on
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
    _cube_mesh = GenMeshCube(1.0f, 1.0f, 1.0f);
    _plane_mesh = GenMeshPlane(1.0f, 1.0f, 1, 1);
    _mesh_material = LoadMaterialDefault();
    _meshes_loaded = true;

    // Files first; the copy embedded at build time if they're missing or
    // don't compile. On a compile/link failure raylib hands back its
    // default shader instead (with the GLSL error in the log) — if even
    // the embedded copy fails, that's the signal to fall back to unlit
    // rendering and CPU skinning.
    Shader lit{};
    if (!compile_lit_from_files(lit)) {
        TraceLog(LOG_INFO, "SHADER: using the lit shader built into the renderer");
        lit = LoadShaderFromMemory(embedded_shaders::lit_vs, embedded_shaders::lit_fs);
    }
    _lit = lit.id != rlGetShaderIdDefault();
    if (_lit)
        adopt_lit_shader(lit);
}

bool RaylibRenderer::compile_lit_from_files(Shader &out) const
{
    if (!FileExists(lit_vertex_path.c_str()) || !FileExists(lit_fragment_path.c_str()))
        return false;

    // Recorded before compiling: a file that fails to compile isn't
    // retried by the hot reload until it's saved again.
    _lit_vertex_mtime = GetFileModTime(lit_vertex_path.c_str());
    _lit_fragment_mtime = GetFileModTime(lit_fragment_path.c_str());

    char *vertex = LoadFileText(lit_vertex_path.c_str());
    char *fragment = LoadFileText(lit_fragment_path.c_str());
    Shader shader = (vertex && fragment) ? LoadShaderFromMemory(vertex, fragment) : Shader{};
    UnloadFileText(vertex);
    UnloadFileText(fragment);

    if (shader.id == 0 || shader.id == rlGetShaderIdDefault()) {
        TraceLog(LOG_WARNING, "SHADER: [%s/lit.*] failed to compile (see above)", kShaderDir);
        return false;
    }
    TraceLog(LOG_INFO, "SHADER: [%s/lit.*] loaded", kShaderDir);
    out = shader;
    return true;
}

void RaylibRenderer::adopt_lit_shader(Shader shader) const
{
    _lit_shader = shader;
    _lit_locs.use_skinning = GetShaderLocation(_lit_shader, "useSkinning");
    _lit_locs.checker_tile = GetShaderLocation(_lit_shader, "checkerTile");
    _lit_locs.checker_color = GetShaderLocation(_lit_shader, "checkerColor");
    _lit_locs.ambient = GetShaderLocation(_lit_shader, "ambient");
    _lit_locs.light_count = GetShaderLocation(_lit_shader, "lightCount");
    _lit_locs.light_directional = GetShaderLocation(_lit_shader, "lightDirectional");
    _lit_locs.light_color = GetShaderLocation(_lit_shader, "lightColor");
    _lit_locs.light_direction = GetShaderLocation(_lit_shader, "lightDirection");
    _lit_locs.light_position = GetShaderLocation(_lit_shader, "lightPosition");
    _lit_locs.light_range = GetShaderLocation(_lit_shader, "lightRange");
    _mesh_material.shader = _lit_shader;

    // A fresh program starts with every uniform at 0: forget what the
    // per-draw caches think is set, and default to fully lit until the
    // next frame supplies its own lighting.
    _current_use_skinning = -1;
    _current_checker_tile = -1.0f;
    set_lighting(SceneLighting{});
    set_use_skinning(false);
    set_checker(0.0f, ::WHITE);
}

void RaylibRenderer::reload_shaders_if_changed() const
{
    // Only a running lit shader can be swapped: without one the driver
    // couldn't even compile the embedded copy.
    if (!_lit || GetTime() < _next_shader_check)
        return;
    _next_shader_check = GetTime() + kShaderCheckInterval;

    if (!FileExists(lit_vertex_path.c_str()) || !FileExists(lit_fragment_path.c_str()))
        return;
    if (GetFileModTime(lit_vertex_path.c_str()) == _lit_vertex_mtime
        && GetFileModTime(lit_fragment_path.c_str()) == _lit_fragment_mtime)
        return;

    Shader fresh{};
    if (!compile_lit_from_files(fresh)) {
        TraceLog(LOG_WARNING, "SHADER: hot reload failed, keeping the previous lit shader");
        return;
    }

    // Every material still pointing at the old program moves to the new
    // one before it's released.
    Shader const old = _lit_shader;
    for (auto const& [id, loaded] : _models) {
        for (int i = 0; i < loaded.model.materialCount; ++i) {
            if (loaded.model.materials[i].shader.id == old.id)
                loaded.model.materials[i].shader = fresh;
        }
    }
    adopt_lit_shader(fresh);
    UnloadShader(old);
    TraceLog(LOG_INFO, "SHADER: lit shader hot-reloaded");
}

void RaylibRenderer::set_use_skinning(bool skinning) const
{
    int const value = skinning ? 1 : 0;
    if (!_lit || value == _current_use_skinning)
        return;
    SetShaderValue(_lit_shader, _lit_locs.use_skinning, &value, SHADER_UNIFORM_INT);
    _current_use_skinning = value;
}

void RaylibRenderer::set_checker(float tile_size, ::Color checker_color) const
{
    if (!_lit)
        return;
    // Plain surfaces (tile 0) are the common case: skip the upload when
    // nothing changes.
    if (tile_size != _current_checker_tile) {
        SetShaderValue(_lit_shader, _lit_locs.checker_tile, &tile_size, SHADER_UNIFORM_FLOAT);
        _current_checker_tile = tile_size;
    }
    if (tile_size > 0.0f) {
        Vector4 const color = ColorNormalize(checker_color);
        SetShaderValue(_lit_shader, _lit_locs.checker_color, &color, SHADER_UNIFORM_VEC4);
    }
}

void RaylibRenderer::set_lighting(SceneLighting const& lighting) const
{
    if (!_lit)
        return;

    int directional[kMaxLights]{};
    Vector3 color[kMaxLights]{};
    Vector3 direction[kMaxLights]{};
    Vector3 position[kMaxLights]{};
    float range[kMaxLights]{};
    int const count = static_cast<int>(std::min<std::size_t>(lighting.lights.size(), kMaxLights));
    for (int i = 0; i < count; ++i) {
        SceneLighting::Light const& light = lighting.lights[static_cast<std::size_t>(i)];
        directional[i] = light.directional ? 1 : 0;
        color[i] = light.color;
        direction[i] = light.direction;
        position[i] = light.position;
        range[i] = light.range;
    }

    SetShaderValue(_lit_shader, _lit_locs.ambient, &lighting.ambient, SHADER_UNIFORM_VEC3);
    SetShaderValue(_lit_shader, _lit_locs.light_count, &count, SHADER_UNIFORM_INT);
    if (count > 0) {
        SetShaderValueV(_lit_shader, _lit_locs.light_directional, directional, SHADER_UNIFORM_INT, count);
        SetShaderValueV(_lit_shader, _lit_locs.light_color, color, SHADER_UNIFORM_VEC3, count);
        SetShaderValueV(_lit_shader, _lit_locs.light_direction, direction, SHADER_UNIFORM_VEC3, count);
        SetShaderValueV(_lit_shader, _lit_locs.light_position, position, SHADER_UNIFORM_VEC3, count);
        SetShaderValueV(_lit_shader, _lit_locs.light_range, range, SHADER_UNIFORM_FLOAT, count);
    }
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
    set_use_skinning(false);
    set_checker(0.0f, ::WHITE);
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    Matrix transform = MatrixMultiply(
        MatrixScale(radius, radius, radius),
        MatrixTranslate(center.x, center.y, center.z));
    DrawMesh(_sphere_mesh, _mesh_material, transform);
}

void RaylibRenderer::draw_cube(Matrix const& transform, ::Color color) const
{
    if (!_meshes_loaded)
        return;
    set_use_skinning(false);
    set_checker(0.0f, ::WHITE);
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    DrawMesh(_cube_mesh, _mesh_material, transform);
}

void RaylibRenderer::draw_plane(Matrix const& transform, ::Color color, ::Color checker_color, float tile_size) const
{
    if (!_meshes_loaded)
        return;
    set_use_skinning(false);
    set_checker(tile_size, checker_color);
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    DrawMesh(_plane_mesh, _mesh_material, transform);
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
        UnloadMesh(_cube_mesh);
        UnloadMesh(_plane_mesh);
        // Not UnloadMaterial: it would also unload the material's shader
        // (the lit one), which is released just below — once.
        MemFree(_mesh_material.maps);
        _meshes_loaded = false;
    }
    if (_lit) {
        UnloadShader(_lit_shader);
        _lit = false;
    }
    CloseAudioDevice();
    CloseWindow();
}

bool RaylibRenderer::should_close() const
{
    return WindowShouldClose();
}

} // namespace renderer
