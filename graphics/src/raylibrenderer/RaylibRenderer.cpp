#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/raylibrenderer/RaylibInitWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibCloseWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibInputSystem.hpp"
#include "graphics/raylibrenderer/RaylibAudioSystem.hpp"
#include "graphics/raylibrenderer/RaylibLoadAssetsSystem.hpp"
#include "graphics/EmbeddedFiles.hpp"
#include "graphics/raylibrenderer/EmbeddedAssets.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <utility>

namespace renderer {

namespace {

// --- Unit cube ---
// A centered 1x1x1 cube whose every face shows a texture the right way up
// and not mirrored, as seen from outside: on the sides the image's top is
// up (+y); on the top face it is toward -z, on the bottom toward +z. A
// render target on a crate reads like a screen whichever side is seen
// (raylib's GenMeshCube maps some faces upside down or mirrored).
Mesh gen_unit_cube()
{
    struct Face {
        Vector3 normal;
        Vector3 up; // the image's up on that face
    };
    Face const faces[6] = {
        { {  0.0f,  0.0f,  1.0f }, { 0.0f, 1.0f,  0.0f } },
        { {  0.0f,  0.0f, -1.0f }, { 0.0f, 1.0f,  0.0f } },
        { {  1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
        { { -1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
        { {  0.0f,  1.0f,  0.0f }, { 0.0f, 0.0f, -1.0f } },
        { {  0.0f, -1.0f,  0.0f }, { 0.0f, 0.0f,  1.0f } },
    };

    Mesh mesh{};
    mesh.vertexCount = 24;
    mesh.triangleCount = 12;
    mesh.vertices = static_cast<float*>(MemAlloc(24 * 3 * sizeof(float)));
    mesh.normals = static_cast<float*>(MemAlloc(24 * 3 * sizeof(float)));
    mesh.texcoords = static_cast<float*>(MemAlloc(24 * 2 * sizeof(float)));
    mesh.indices = static_cast<unsigned short*>(MemAlloc(36 * sizeof(unsigned short)));

    for (int f = 0; f < 6; ++f) {
        Vector3 const n = faces[f].normal;
        Vector3 const up = faces[f].up;
        // Seen from outside (looking along -n), with `up` up: right.
        Vector3 const right = Vector3CrossProduct(up, n);
        // Bottom-left, bottom-right, top-right, top-left: counter-
        // clockwise from outside, so front faces as raylib culls.
        float const corners[4][2] = { { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.5f, 0.5f }, { -0.5f, 0.5f } };
        for (int c = 0; c < 4; ++c) {
            int const v = f * 4 + c;
            Vector3 const p = Vector3Add(Vector3Scale(n, 0.5f),
                Vector3Add(Vector3Scale(right, corners[c][0]), Vector3Scale(up, corners[c][1])));
            mesh.vertices[v * 3 + 0] = p.x;
            mesh.vertices[v * 3 + 1] = p.y;
            mesh.vertices[v * 3 + 2] = p.z;
            mesh.normals[v * 3 + 0] = n.x;
            mesh.normals[v * 3 + 1] = n.y;
            mesh.normals[v * 3 + 2] = n.z;
            // Texture coordinates: (0, 0) the image's top-left.
            mesh.texcoords[v * 2 + 0] = corners[c][0] + 0.5f;
            mesh.texcoords[v * 2 + 1] = 0.5f - corners[c][1];
        }
        unsigned short const base = static_cast<unsigned short>(f * 4);
        unsigned short const order[6] = { 0, 1, 2, 0, 2, 3 };
        for (int i = 0; i < 6; ++i)
            mesh.indices[f * 6 + i] = static_cast<unsigned short>(base + order[i]);
    }
    UploadMesh(&mesh, false);
    return mesh;
}

// Billboards in the shadow pass: rlgl's default vertex stage (its
// attribute and uniform names), and a fragment stage that keeps only
// what's mostly opaque — a sign's letters cast, the clear around them
// doesn't.
constexpr char const* kCutoutFragment = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;
void main()
{
    vec4 color = texture(texture0, fragTexCoord) * fragColor * colDiffuse;
    if (color.a < 0.5)
        discard;
    finalColor = color;
}
)";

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

// All the meshes of a model as one that has no more than a shadow needs: where
// its vertices are and the bones they follow. Without a vertex if that can't be.
Mesh whole_of(Model const &model)
{
    if (model.meshCount < 2)
        return {};
    std::vector<Mesh> bare(model.meshes, model.meshes + model.meshCount);
    std::vector<int> all;
    for (Mesh &mesh : bare) {
        mesh.texcoords = mesh.texcoords2 = mesh.normals = mesh.tangents = nullptr;
        mesh.colors = nullptr;
        mesh.animVertices = mesh.animNormals = nullptr;
        all.push_back(static_cast<int>(all.size()));
    }
    Model shadow = model;
    shadow.meshes = bare.data();
    return can_merge(shadow, all) ? merge_group(shadow, all) : Mesh{};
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

// The normal of each corner: that of the faces around its place that turn from
// its own by less than the angle of that cosine, the large ones counting more.
void smooth_normals(Mesh &mesh, float least)
{
    if (mesh.vertices == nullptr || mesh.normals == nullptr)
        return;
    auto const place = [&](int v) { return Vector3{ mesh.vertices[v * 3], mesh.vertices[v * 3 + 1], mesh.vertices[v * 3 + 2] }; };
    // To the bit: what a file splits at an edge is written twice the same.
    std::map<std::array<float, 3>, std::vector<Vector3>> around;
    auto const key = [](Vector3 at) { return std::array<float, 3>{ at.x, at.y, at.z }; };
    for (int t = 0; t < mesh.triangleCount; ++t) {
        int const corner[3] = { mesh.indices ? mesh.indices[t * 3] : t * 3, mesh.indices ? mesh.indices[t * 3 + 1] : t * 3 + 1, mesh.indices ? mesh.indices[t * 3 + 2] : t * 3 + 2 };
        Vector3 const a = place(corner[0]), b = place(corner[1]), c = place(corner[2]);
        // As long as twice the face is large.
        Vector3 const face = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        for (Vector3 const at : { a, b, c })
            around[key(at)].push_back(face);
    }
    for (int v = 0; v < mesh.vertexCount; ++v) {
        Vector3 const own{ mesh.normals[v * 3], mesh.normals[v * 3 + 1], mesh.normals[v * 3 + 2] };
        Vector3 sum{};
        for (Vector3 const face : around[key(place(v))])
            if (Vector3DotProduct(face, own) > least * Vector3Length(face))
                sum = Vector3Add(sum, face);
        if (Vector3Length(sum) <= 0.0f)
            continue;
        sum = Vector3Normalize(sum);
        std::memcpy(mesh.normals + v * 3, &sum, sizeof(sum));
    }
    if (mesh.animNormals != nullptr)
        std::memcpy(mesh.animNormals, mesh.normals, static_cast<std::size_t>(mesh.vertexCount) * sizeof(Vector3));
    UpdateMeshBuffer(mesh, 2, mesh.normals, mesh.vertexCount * static_cast<int>(sizeof(Vector3)), 0);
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

// What moves the vertices from where they are at rest, as bone_matrix, from a
// Pose's bones.
void skin_from_rest(anim::Model const& model, std::vector<glm::mat4> const& bones, std::vector<Matrix>& matrices)
{
    matrices.resize(model.joints.size());
    for (std::size_t j = 0; j < matrices.size(); ++j) {
        glm::mat4 const g = bones[static_cast<std::size_t>(model.joints[j])] * model.inverse_rests[j];
        matrices[j] = { g[0][0], g[1][0], g[2][0], g[3][0], g[0][1], g[1][1], g[2][1], g[3][1],
            g[0][2], g[1][2], g[2][2], g[3][2], g[0][3], g[1][3], g[2][3], g[3][3] };
    }
}

// raylib bakes glTF and M3D animations at one frame per 17ms (its
// GLTF_ANIMDELAY / M3D_ANIMDELAY), so this turns SkeletalAnimation::time
// into a frame index for those. IQM clips come through at whatever rate
// they were exported with (raylib doesn't expose it) — usually close.
constexpr float kAnimationFramesPerSecond = 1000.0f / 17.0f;

// A model's pose texture (LoadedModel::pose_texture): this many texels a
// row — 256 bone matrices — whatever the skeleton, so even thousands of
// frames stay a short, wide texture any GPU takes. A multiple of 4: a
// matrix never straddles two rows.
constexpr int kPoseTextureWidth = 1024;

// Where the lit shader's files live: the source tree in Debug builds (so
// edits there are hot-reloaded), the copy shipped next to the renderer in
// Release — see graphics/CMakeLists.txt.
constexpr const char *kShaderDir = SOLYPENGINE_SHADER_DIR;

// Shadow map resolution (square). 2048 over the default 800-unit area is
// ~0.4 units per texel: crisp enough for characters, cheap enough to
// render every frame.
// An outline font (.ttf, .otf) with the accents of western languages, large
// enough for the titles of a big screen; LoadFont has neither. Smaller, it is
// drawn from pictures made each half as big as the one before, from the one
// just above twice the size: the nearest alone would be blurred.
Font load_font(std::string const& path)
{
    if (!IsFileExtension(path.c_str(), ".ttf;.otf"))
        return LoadFont(path.c_str());
    std::vector<int> characters;
    for (int c = 32; c < 384; ++c)
        characters.push_back(c);
    for (int const c : { 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2039, 0x203A, 0x20AC })
        characters.push_back(c);
    constexpr int kSize = 128;
    constexpr int kRoom = 12; // around each letter, or the small pictures mix them
    Font font{};
    font.baseSize = kSize;
    font.glyphCount = static_cast<int>(characters.size());
    font.glyphPadding = kRoom;
    int size = 0;
    unsigned char *const file = LoadFileData(path.c_str(), &size);
    if (file)
        font.glyphs = LoadFontData(file, size, kSize, characters.data(), font.glyphCount, FONT_DEFAULT);
    UnloadFileData(file);
    if (!font.glyphs)
        return LoadFont(path.c_str());
    Image const atlas = GenImageFontAtlas(font.glyphs, &font.recs, font.glyphCount, kSize, kRoom, 0);
    font.texture = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    GenTextureMipmaps(&font.texture);
    SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
    rlTextureParameters(font.texture.id, RL_TEXTURE_MIPMAP_BIAS_RATIO, -100);
    return font;
}

constexpr int kShadowMapSize = 2048;
// One side of a lamp's, a quarter turn wide: 24 MB for the six of a lamp.
constexpr int kLampSide = 1024;
// How far back along the light's direction the shadow camera sits from
// the point it's centered on — must clear the tallest thing that should
// cast a shadow (enemies drop in from 450 up), and what is at the edge of a
// large area, on the light's side.
float shadow_camera_distance(float area) { return std::max(700.0f, area * 0.75f); }

}

RaylibRenderer::~RaylibRenderer()
{
    // Normally a no-op: close_window already released everything while
    // the context still existed. Only matters if the window never closed
    // through the Shutdown phase.
    unload_all();
}

unsigned int RaylibRenderer::soft_spot() const
{
    if (_soft_spot.id == 0) {
        constexpr int kSide = 64;
        Image image = GenImageColor(kSide, kSide, ::Color{ 255, 255, 255, 0 });
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) {
                glm::vec2 const from = (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f) / (kSide * 0.5f) - 1.0f;
                float const in = std::max(1.0f - glm::length(from), 0.0f);
                // White to its edge, only clearer: nothing dark around it.
                ImageDrawPixel(&image, x, y, { 255, 255, 255, static_cast<unsigned char>(255.0f * in * in * (3.0f - 2.0f * in)) });
            }
        _soft_spot = LoadTextureFromImage(image);
        UnloadImage(image);
        SetTextureFilter(_soft_spot, TEXTURE_FILTER_BILINEAR);
    }
    return _soft_spot.id;
}

void RaylibRenderer::draw_loading() const
{
    _loading_drawn = std::chrono::steady_clock::now();
    BeginDrawing();
    ClearBackground({ 16, 20, 25, 255 });
    int const size = std::max(GetScreenHeight() / 24, 20), across = GetScreenWidth() / 2, down = GetScreenHeight() / 2;
    DrawText("Loading", across - MeasureText("Loading", size) / 2, down - size, size, { 224, 229, 226, 255 });
    // Back and forth: it isn't stuck.
    int const wide = size * 8, part = wide / 4;
    float const way = 0.5f - 0.5f * std::cos(static_cast<float>(GetTime()) * 3.0f);
    DrawRectangle(across - wide / 2, down + size / 2, wide, 4, { 52, 62, 72, 255 });
    DrawRectangle(across - wide / 2 + static_cast<int>(way * static_cast<float>(wide - part)), down + size / 2, part, 4, { 240, 170, 60, 255 });
    EndDrawing();
}

void RaylibRenderer::answer_while_loading() const
{
    if (std::chrono::steady_clock::now() - _loading_drawn > std::chrono::milliseconds(100))
        draw_loading();
}

void RaylibRenderer::load_assets(std::vector<std::pair<AssetId, assets::AssetVariant>> const& pending)
{
    // Incremental: loads exactly what AssetStore::take_pending() handed
    // over, not the whole store — called every Graphics frame, so it must
    // never touch already-loaded, possibly-in-use entries (a sound
    // mid-playback, a texture mid-draw).
    // A few at a time go unseen; many, as at the start, say so.
    _loading_drawn = std::chrono::steady_clock::now();
    for (auto const& [id, variant] : pending)
    {
        answer_while_loading();
        std::visit([this, id](auto const& asset)
        {
            using T = std::decay_t<decltype(asset)>;

            if constexpr (std::is_same_v<T, assets::TextureAsset>)
            {
                _textures.emplace(id, LoadTexture(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::FontAsset>)
            {
                _fonts.emplace(id, load_font(asset.get_path()));
            }
            else if constexpr (std::is_same_v<T, assets::SoundAsset>)
            {
                _speaker.add(id, asset.get_path());
            }
            else if constexpr (std::is_same_v<T, assets::MusicAsset>)
            {
                // Read as it plays: raylib doesn't go through our loader.
                if (auto const embedded = assets::find_embedded_file(asset.get_path()))
                    _musics.emplace(id, LoadMusicStreamFromMemory(GetFileExtension(asset.get_path().c_str()),
                        embedded->data(), static_cast<int>(embedded->size())));
                else
                    _musics.emplace(id, LoadMusicStream(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::ShaderAsset>)
            {
                _library.add_custom(id, asset.get_vertex_path(), asset.get_fragment_path());
            }
            else if constexpr (std::is_same_v<T, assets::ModelAsset>)
            {
                load_model(id, asset.get_path(), asset.get_smooth());
            }
            else if constexpr (std::is_same_v<T, assets::RenderTargetAsset>)
            {
                RenderTexture2D target = LoadRenderTexture(std::max(asset.get_width(), 1), std::max(asset.get_height(), 1));
                // Shown on surfaces at every angle and distance: smooth it.
                SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);
                _targets.emplace(id, target);
            }
        }, variant);
    }
}

void RaylibRenderer::load_model(AssetId id, std::string const& path, float smooth)
{
    LoadedModel loaded;
    loaded.model = LoadModel(path.c_str());
    if (!IsModelValid(loaded.model)) {
        TraceLog(LOG_WARNING, "MODEL: [%s] failed to load, entities using it won't be drawn", path.c_str());
        UnloadModel(loaded.model);
        return;
    }

    int const meshes_in_file = loaded.model.meshCount;
    if (smooth > 0.0f)
        for (int m = 0; m < loaded.model.meshCount; ++m)
            smooth_normals(loaded.model.meshes[m], std::cos(smooth * DEG2RAD));
    merge_meshes_by_material(loaded.model);
    TraceLog(LOG_INFO, "MODEL: [%s] %d meshes merged into %d (one per material where possible)",
        path.c_str(), meshes_in_file, loaded.model.meshCount);
    if (_library.ok()) {
        loaded.whole = whole_of(loaded.model);
        loaded.whole_bone_matrices = loaded.whole.boneMatrices;
    }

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

    // Every model is lit, skinned or not (useSkinning picks per draw); a
    // Material or the shadow pass swaps in another shader just for a draw.
    if (_library.ok()) {
        for (int i = 0; i < loaded.model.materialCount; ++i)
            loaded.model.materials[i].shader = _library.lit().shader;
    }

    if (loaded.skinned && _library.ok()) {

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

        // The same on the GPU, then the bind pose, for instanced draws.
        std::size_t const matrices = loaded.pose_cache.size() + bones;
        std::size_t const texels = matrices * 4;
        int const rows = static_cast<int>((texels + kPoseTextureWidth - 1) / kPoseTextureWidth);
        std::vector<float> data(static_cast<std::size_t>(rows) * kPoseTextureWidth * 4, 0.0f);
        auto put = [&data](std::size_t index, Matrix const& m) {
            float const columns[16] = { m.m0, m.m1, m.m2, m.m3, m.m4, m.m5, m.m6, m.m7,
                m.m8, m.m9, m.m10, m.m11, m.m12, m.m13, m.m14, m.m15 };
            std::memcpy(&data[index * 16], columns, sizeof(columns));
        };
        for (std::size_t i = 0; i < loaded.pose_cache.size(); ++i)
            put(i, loaded.pose_cache[i]);
        for (std::size_t b = 0; b < bones; ++b)
            put(loaded.pose_cache.size() + b, loaded.bind_pose[b]);
        loaded.bind_pose_index = static_cast<int>(loaded.pose_cache.size());
        loaded.pose_texture = rlLoadTexture(data.data(), kPoseTextureWidth, rows,
            PIXELFORMAT_UNCOMPRESSED_R32G32B32A32, 1);
        if (loaded.pose_texture == 0)
            TraceLog(LOG_WARNING, "MODEL: [%s] no pose texture — its entities are drawn one by one", path.c_str());
    }

    BoundingBox box = GetModelBoundingBox(loaded.model);
    loaded.radius = std::max(box.max.x - box.min.x, box.max.z - box.min.z) * 0.5f;
    loaded.low = { box.min.x, box.min.y, box.min.z };
    loaded.high = { box.max.x, box.max.y, box.max.z };

    _models[id] = std::move(loaded);
}

float RaylibRenderer::model_radius(AssetId id) const
{
    auto it = _models.find(id);
    return it != _models.end() ? it->second.radius : 0.0f;
}

bool RaylibRenderer::model_bounds(AssetId id, glm::vec3& low, glm::vec3& high) const
{
    auto it = _models.find(id);
    if (it == _models.end())
        return false;
    low = it->second.low;
    high = it->second.high;
    return true;
}

void RaylibRenderer::draw_model(AssetId id, Matrix const& transform, ::Color tint, int clip, float time, bool looping,
    float specular, components3d::Material const* material, components3d::Pose const* pose, components3d::MaterialColors const* colors) const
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

        if (_library.ok()) {
            // The meshes are shared by every entity using this asset, so
            // they're repointed on every draw — at a precomputed frame, or
            // at the bind pose (identity, since raylib stores bind-inverse *
            // pose) for an unanimated entity. DrawMesh only reads them.
            int const offset = pose_offset(loaded, clip, time, looping);
            Matrix const *matrices = offset >= 0 ? &loaded.pose_cache[static_cast<std::size_t>(offset)] : loaded.bind_pose.data();
            if (pose && pose->model && pose->model->joints.size() == static_cast<std::size_t>(loaded.bone_count)
                && !pose->drawn.empty()) {
                skin_from_rest(*pose->model, pose->drawn, _pose_matrices);
                matrices = _pose_matrices.data();
            }
            if (_depth_pass && loaded.whole.vertexCount > 0) {
                if (ShaderLibrary::Program *program = program_for(nullptr)) {
                    _library.prepare(*program, true, 0.0f, ::WHITE, specular, nullptr);
                    Mesh whole = loaded.whole;
                    whole.boneMatrices = const_cast<Matrix *>(matrices);
                    Material plain = model.materials[0];
                    plain.shader = program->shader;
                    DrawMesh(whole, plain, transform);
                }
                return;
            }
            for (int m = 0; m < model.meshCount; ++m) {
                if (loaded.own_bone_matrices[static_cast<std::size_t>(m)] != nullptr)
                    model.meshes[m].boneMatrices = const_cast<Matrix *>(matrices);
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

    if (!_library.ok()) {
        DrawModel(model, { 0.0f, 0.0f, 0.0f }, 1.0f, tint);
        return;
    }
    if (_depth_pass && !loaded.skinned && loaded.whole.vertexCount > 0) {
        if (ShaderLibrary::Program *program = program_for(nullptr)) {
            _library.prepare(*program, false, 0.0f, ::WHITE, specular, nullptr);
            Material plain = model.materials[0];
            plain.shader = program->shader;
            DrawMesh(loaded.whole, plain, transform);
        }
        return;
    }

    ShaderLibrary::Program *program = program_for(material);
    if (program == nullptr)
        return;
    _library.prepare(*program, loaded.skinned, 0.0f, ::WHITE, specular, material);

    // The model's materials hold the lit shader; another program (a
    // Material's, the shadow pass's) is swapped in for this draw only.
    Shader const lit = _library.lit().shader;
    bool const swap = program->shader.id != lit.id;
    if (swap) {
        for (int i = 0; i < model.materialCount; ++i)
            model.materials[i].shader = program->shader;
    }
    // Same for a Material's texture: swapped in, then each material's own
    // put back (the materials are shared by every entity of this model).
    Texture2D const* texture = material_texture(material);
    std::vector<Texture2D> own_textures;
    if (texture != nullptr) {
        own_textures.reserve(static_cast<std::size_t>(model.materialCount));
        for (int i = 0; i < model.materialCount; ++i) {
            own_textures.push_back(model.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture);
            model.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = *texture;
        }
    }
    // And the same for its colors. raylib puts a material of its own before
    // the file's.
    std::vector<::Color> own_colors;
    if (colors != nullptr) {
        for (int i = 1; i < model.materialCount && static_cast<std::size_t>(i) <= colors->colors.size(); ++i) {
            ::Color& color = model.materials[i].maps[MATERIAL_MAP_DIFFUSE].color;
            own_colors.push_back(color);
            renderer::Color const& own = colors->colors[static_cast<std::size_t>(i - 1)];
            color = ColorFromNormalized({ own.r(), own.g(), own.b(), own.a() });
        }
    }
    DrawModel(model, { 0.0f, 0.0f, 0.0f }, 1.0f, tint);
    for (std::size_t i = 0; i < own_colors.size(); ++i)
        model.materials[i + 1].maps[MATERIAL_MAP_DIFFUSE].color = own_colors[i];
    for (std::size_t i = 0; i < own_textures.size(); ++i)
        model.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = own_textures[i];
    if (swap) {
        for (int i = 0; i < model.materialCount; ++i)
            model.materials[i].shader = lit;
    }
}

void RaylibRenderer::draw_highlight(AssetId id, Matrix const& transform, Color const& color, int clip, float time, bool looping, components3d::Pose const* pose) const
{
    if (!_library.ok() || !_library.highlight().ok)
        return;
    components3d::Material material;
    material.set("highlightColor", glm::vec4(color.r(), color.g(), color.b(), color.a()));
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlDisableDepthMask();
    _highlight_pass = true;
    draw_model(id, transform, ::WHITE, clip, time, looping, 0.0f, &material, pose);
    _highlight_pass = false;
    rlEnableDepthMask();
    rlEnableDepthTest();
}

int RaylibRenderer::pose_offset(LoadedModel const& loaded, int clip, float time, bool looping)
{
    if (clip < 0 || clip >= loaded.animation_count || loaded.bone_count <= 0)
        return -1;
    int const first = loaded.clip_first_frame[static_cast<std::size_t>(clip)];
    if (first < 0)
        return -1;
    int const frame_count = loaded.animations[clip].frameCount;
    int const frame = static_cast<int>(time * kAnimationFramesPerSecond);
    int const at = looping
        ? ((frame % frame_count) + frame_count) % frame_count
        : std::clamp(frame, 0, frame_count - 1);
    return (first + at) * loaded.bone_count;
}

bool RaylibRenderer::draw_models_instanced(AssetId id, ModelInstance const* instances, int count, float specular) const
{
    auto it = _models.find(id);
    if (it == _models.end() || !_meshes_loaded || !_library.ok())
        return false;
    LoadedModel const& loaded = it->second;
    bool const skinned = loaded.skinned;
    if (skinned && loaded.pose_texture == 0)
        return false;
    ShaderLibrary::Program& program = _depth_pass ? _library.depth_instanced() : _library.lit_instanced();
    if (!program.ok)
        return false;
    if (count <= 0)
        return true;

    // Each instance's placement, its bottom row (0, 0, 0, 1) swapped for
    // its pose and tint — see lit_instanced.vs.
    _instance_matrices.resize(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        ModelInstance const& instance = instances[i];
        Matrix m = instance.transform;
        int pose = loaded.bind_pose_index;
        if (skinned) {
            int const offset = pose_offset(loaded, instance.clip, instance.time, instance.looping);
            if (offset >= 0)
                pose = offset;
        }
        m.m3 = static_cast<float>(pose);
        m.m7 = static_cast<float>(instance.tint.r * 65536 + instance.tint.g * 256 + instance.tint.b);
        m.m11 = static_cast<float>(instance.tint.a);
        m.m15 = 1.0f;
        _instance_matrices[static_cast<std::size_t>(i)] = m;
    }

    _library.prepare(program, skinned, 0.0f, ::WHITE, specular, nullptr);
    _library.prepare_instanced(program, true);
    if (skinned) {
        rlActiveTextureSlot(ShaderLibrary::kBoneTextureSlot);
        rlEnableTexture(loaded.pose_texture);
        rlActiveTextureSlot(0);
    }
    bool const whole = _depth_pass && loaded.whole.vertexCount > 0;
    for (int m = 0; m < (whole ? 1 : loaded.model.meshCount); ++m) {
        Mesh const& mesh = whole ? loaded.whole : loaded.model.meshes[m];
        // A copy: the model's own materials keep the lit shader.
        Material material = loaded.model.materials[whole ? 0 : loaded.model.meshMaterial[m]];
        material.shader = program.shader;
        DrawMeshInstanced(mesh, material, _instance_matrices.data(), count);
        // DrawMeshInstanced leaves the per-instance attribute enabled on
        // the mesh's vertex array, over a buffer it has deleted: these
        // meshes are drawn one by one too (with a Material, say).
        rlEnableVertexArray(mesh.vaoId);
        for (int column = 0; column < 4; ++column)
            rlDisableVertexAttribute(static_cast<unsigned int>(ShaderLibrary::kInstanceLocation + column));
        rlDisableVertexArray();
    }
    if (skinned) {
        rlActiveTextureSlot(ShaderLibrary::kBoneTextureSlot);
        rlDisableTexture();
        rlActiveTextureSlot(0);
    }
    return true;
}

ShaderLibrary::Program* RaylibRenderer::program_for(components3d::Material const* material) const
{
    if (_depth_pass)
        return _library.depth().ok ? &_library.depth() : nullptr;
    if (_highlight_pass)
        return &_library.highlight();
    if (material != nullptr && material->shader.value() != 0)
        return &_library.resolve(material->shader);
    return &_library.lit();
}

void RaylibRenderer::draw_primitive(Mesh const& mesh, Matrix const& transform, ::Color color,
    ::Color checker_color, float tile_size, float specular, components3d::Material const* material, components3d::Surface surface) const
{
    if (!_meshes_loaded)
        return;

    // DrawMesh takes the Material by value, but its maps array is shared
    // — setting the color here is what this draw call uses. Safe: only
    // ever called from the render thread, one draw at a time.
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;

    if (!_library.ok()) {
        _mesh_material.shader = _default_shader;
        DrawMesh(mesh, _mesh_material, transform);
        return;
    }

    ShaderLibrary::Program* program = program_for(material);
    if (program == nullptr)
        return;
    _mesh_material.shader = program->shader;
    _library.prepare(*program, false, tile_size, checker_color, specular, material, surface);
    Texture2D const* texture = material_texture(material);
    if (texture == nullptr) {
        DrawMesh(mesh, _mesh_material, transform);
        return;
    }
    Texture2D const plain = _mesh_material.maps[MATERIAL_MAP_DIFFUSE].texture;
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].texture = *texture;
    DrawMesh(mesh, _mesh_material, transform);
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].texture = plain;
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
    if (auto it = _textures.find(id); it != _textures.end())
        return &it->second;
    if (auto it = _targets.find(id); it != _targets.end())
        return &it->second.texture;
    return nullptr;
}

const Texture2D* RaylibRenderer::get_smooth_texture(AssetId id) const
{
    auto const it = _textures.find(id);
    if (it == _textures.end())
        return get_texture(id);
    if (_smoothed.insert(id).second && it->second.id != 0) {
        Texture2D& texture = const_cast<Texture2D&>(it->second); // its count of mipmaps
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(texture, TEXTURE_WRAP_CLAMP);
    }
    return &it->second;
}

RenderTexture2D const* RaylibRenderer::get_target(AssetId id) const
{
    auto it = _targets.find(id);
    return it != _targets.end() ? &it->second : nullptr;
}

Texture2D const* RaylibRenderer::material_texture(components3d::Material const* material) const
{
    if (material == nullptr || material->texture.value() == 0 || _depth_pass
        || material->texture.value() == _current_target)
        return nullptr;
    return get_texture(material->texture);
}

const Font* RaylibRenderer::get_font(AssetId id) const
{
    auto it = _fonts.find(id);
    return it != _fonts.end() ? &it->second : nullptr;
}

const Music* RaylibRenderer::get_music(AssetId id) const
{
    auto it = _musics.find(id);
    return it != _musics.end() ? &it->second : nullptr;
}

void RaylibRenderer::unload_all()
{
    for (auto& [id, tex] : _textures) UnloadTexture(tex);
    for (auto& [id, target] : _targets) UnloadRenderTexture(target);
    _targets.clear();
    for (auto& [id, font] : _fonts) UnloadFont(font);
    _speaker.clear();
    for (auto& [id, music] : _musics) UnloadMusicStream(music);
    for (auto& [id, loaded] : _models) {
        // Draws repoint boneMatrices into pose_cache/bind_pose; UnloadMesh
        // frees whatever it points to, so hand it back its own arrays.
        for (int m = 0; m < loaded.model.meshCount; ++m)
            loaded.model.meshes[m].boneMatrices = loaded.own_bone_matrices[static_cast<std::size_t>(m)];
        // UnloadModel frees meshes and material maps but leaves shaders
        // alone (they may be shared) — the ShaderLibrary releases them on
        // its own, in close_window.
        UnloadModel(loaded.model);
        if (loaded.whole.vertexCount > 0) {
            loaded.whole.boneMatrices = loaded.whole_bone_matrices;
            UnloadMesh(loaded.whole);
        }
        UnloadModelAnimations(loaded.animations, loaded.animation_count);
        if (loaded.pose_texture != 0)
            rlUnloadTexture(loaded.pose_texture);
    }

    _textures.clear();
    _smoothed.clear();
    _fonts.clear();
    _musics.clear();
    _models.clear();
}

glm::vec2 RaylibRenderer::measure_text(components2d::Text const& text) const
{
    Font const* custom_font = get_font(text.font);
    Vector2 const size = MeasureTextEx(custom_font ? *custom_font : GetFontDefault(), text.content.c_str(), text.size, kTextSpacing);
    return { size.x, size.y };
}

void RaylibRenderer::init_window(int width, int height, const std::string& title, bool resizable) const
{
    read_embedded_assets();
    if (resizable)
        SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(width, height, title.c_str());
    // Before what takes long: an empty window looks stuck.
    draw_loading();
    InitAudioDevice();

    // 8x8 is plenty for a bullet seen from a chase camera, not for a ball up
    // close: one mesh for each size on the screen (ball_detail).
    for (int i = 0; i < kBallDetails; ++i) {
        _sphere_meshes[static_cast<std::size_t>(i)] = GenMeshSphere(1.0f, 8 << std::max(i - 1, 0), 8 << i);
        _sphere_meshes_instanced[static_cast<std::size_t>(i)] = GenMeshSphere(1.0f, 8 << std::max(i - 1, 0), 8 << i);
    }
    _cube_mesh = gen_unit_cube();
    _plane_mesh = GenMeshPlane(1.0f, 1.0f, 1, 1);
    _cube_mesh_instanced = gen_unit_cube();
    _mesh_material = LoadMaterialDefault();
    _meshes_loaded = true;

    // Keep raylib's own shader around for when the lit one can't be used.
    _default_shader = _mesh_material.shader;
    _cutout_shader = LoadShaderFromMemory(nullptr, kCutoutFragment);
    if (_cutout_shader.id == 0 || _cutout_shader.id == rlGetShaderIdDefault()) {
        TraceLog(LOG_WARNING, "SHADER: no cutout shader — billboards cast no shadow");
        _cutout_shader = Shader{};
    }
    if (!_library.init(kShaderDir))
        TraceLog(LOG_WARNING, "SHADER: no lit shader could be compiled — drawing unlit");
    answer_while_loading();
    _effects.init(_library);
    draw_loading();
}

void RaylibRenderer::set_scene(SceneUniforms const& scene) const
{
    if (_library.ok())
        _library.set_scene(scene);
}

void RaylibRenderer::load_surface_pictures(std::string const& dir) const
{
    if (_library.ok())
        _library.load_pictures(dir, [this] { answer_while_loading(); });
}

void RaylibRenderer::reload_shaders_if_changed() const
{
    if (!_library.ok())
        return;
    _library.reload_if_changed([this](Shader const& old_shader, Shader const& new_shader) {
        // Every model material still holding the old lit program moves to
        // the new one before it's released.
        for (auto const& [id, loaded] : _models) {
            for (int i = 0; i < loaded.model.materialCount; ++i) {
                if (loaded.model.materials[i].shader.id == old_shader.id)
                    loaded.model.materials[i].shader = new_shader;
            }
        }
    });
}

bool RaylibRenderer::ensure_shadow_target() const
{
    return _shadow_target.id != 0 || make_shadow_target(_shadow_target, kShadowMapSize, kShadowMapSize);
}

bool RaylibRenderer::begin_still_shadows() const
{
    if (!_depth_pass || (_still_shadows.id == 0 && !make_shadow_target(_still_shadows, kShadowMapSize, kShadowMapSize)))
        return false;
    // The same size and the same camera: only where it goes changes.
    rlDrawRenderBatchActive();
    rlEnableFramebuffer(_still_shadows.id);
    rlClearScreenBuffers();
    return true;
}

void RaylibRenderer::end_still_shadows() const
{
    rlDrawRenderBatchActive();
    rlEnableFramebuffer(_shadow_target.id);
}

bool RaylibRenderer::put_still_shadows() const
{
    if (_still_shadows.id == 0)
        return false;
    constexpr int kDepth = 0x00000100; // GL_DEPTH_BUFFER_BIT
    rlBindFramebuffer(RL_READ_FRAMEBUFFER, _still_shadows.id);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, _shadow_target.id);
    rlBlitFramebuffer(0, 0, kShadowMapSize, kShadowMapSize, 0, 0, kShadowMapSize, kShadowMapSize, kDepth);
    rlEnableFramebuffer(_shadow_target.id);
    return true;
}

bool RaylibRenderer::make_shadow_target(RenderTexture2D& made, int width, int height)
{

    // A depth-only render target (raylib's RenderTexture2D, with just the
    // depth attachment set): its width/height still have to be filled in,
    // BeginTextureMode sizes the viewport from them.
    RenderTexture2D target{};
    target.id = rlLoadFramebuffer();
    target.texture.width = width;
    target.texture.height = height;
    if (target.id == 0)
        return false;

    rlEnableFramebuffer(target.id);
    target.depth.id = rlLoadTextureDepth(width, height, false);
    target.depth.width = width;
    target.depth.height = height;
    target.depth.format = 19; // DEPTH_COMPONENT_24BIT, as in raylib's own shadowmap example
    target.depth.mipmaps = 1;
    rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    bool const complete = rlFramebufferComplete(target.id);
    rlDisableFramebuffer();

    if (!complete) {
        TraceLog(LOG_WARNING, "SHADOWS: couldn't create the shadow map framebuffer — shadows off");
        rlUnloadFramebuffer(target.id);
        rlUnloadTexture(target.depth.id);
        return false;
    }
    made = target;
    return true;
}

bool RaylibRenderer::begin_shadow_pass(Vector3 focus, Vector3 light_direction, float area) const
{
    if (!_library.ok() || !_library.depth().ok || !ensure_shadow_target())
        return false;

    Vector3 const direction = Vector3Normalize(light_direction);
    Camera3D light_camera{};
    light_camera.target = focus;
    light_camera.position = Vector3Subtract(focus, Vector3Scale(direction, shadow_camera_distance(area)));
    // Any up vector not parallel to the light's direction.
    light_camera.up = std::abs(direction.y) > 0.99f ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
    _shadow_area = area;
    light_camera.fovy = area; // orthographic: the view's height, in world units
    light_camera.projection = CAMERA_ORTHOGRAPHIC;

    // The shadow map is bound for sampling during the main pass — not
    // while it's being rendered into.
    rlActiveTextureSlot(15);
    rlDisableTexture();
    rlActiveTextureSlot(0);

    BeginTextureMode(_shadow_target);
    ClearBackground(::WHITE);
    rlSetClipPlanes(1.0, shadow_camera_distance(area) * 2.0);
    BeginMode3D(light_camera);
    _light_view_projection = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    _depth_pass = true;
    return true;
}

void RaylibRenderer::end_shadow_pass(SceneUniforms& scene, int shadow_light) const
{
    EndMode3D();
    EndTextureMode();
    _depth_pass = false;

    scene.shadow_light = shadow_light;
    scene.light_view_projection = _light_view_projection;
    scene.shadow_map = _shadow_target.depth.id;
    scene.shadow_texel = 1.0f / static_cast<float>(kShadowMapSize);
    scene.shadow_world_texel = _shadow_area * scene.shadow_texel;
}

// For a sampler2DShadow: what is read is how much of the four texels around is farther
// than the depth asked for. rlgl has no name for it.
static void compare_when_read(unsigned int texture)
{
    using Set = void (*)(unsigned int target, unsigned int what, int value);
    auto const set = reinterpret_cast<Set>(glfwGetProcAddress("glTexParameteri"));
    if (set == nullptr)
        return;
    constexpr unsigned int kTexture2D = 0x0DE1;
    rlTextureParameters(texture, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(texture, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlEnableTexture(texture);
    set(kTexture2D, 0x884C, 0x884E); // GL_TEXTURE_COMPARE_MODE: GL_COMPARE_REF_TO_TEXTURE
    set(kTexture2D, 0x884D, 0x0203); // GL_TEXTURE_COMPARE_FUNC: GL_LEQUAL
    rlDisableTexture();
}

bool RaylibRenderer::room_for_lamp_shadows(int lamps) const
{
    if (_lamp_shadows.id != 0 && _lamp_shadows.texture.height >= lamps * kLampSide)
        return true;
    if (_lamp_shadows.id != 0) {
        rlUnloadTexture(_lamp_shadows.depth.id);
        rlUnloadFramebuffer(_lamp_shadows.id);
        _lamp_shadows = RenderTexture2D{};
    }
    int rows = 1;
    while (rows < lamps)
        rows *= 2;
    if (make_shadow_target(_lamp_shadows, kLampSide * 6, kLampSide * rows))
        compare_when_read(_lamp_shadows.depth.id);
    return false;
}

bool RaylibRenderer::begin_lamp_shadows() const
{
    if (!_library.ok() || !_library.depth().ok || _lamp_shadows.id == 0)
        return false;
    // Not sampled while it is drawn.
    rlActiveTextureSlot(16);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    BeginTextureMode(_lamp_shadows);
    rlEnableScissorTest();
    _before_lamps_view = rlGetMatrixModelview();
    _before_lamps_projection = rlGetMatrixProjection();
    rlEnableDepthTest();
    _depth_pass = true;
    return true;
}

// The six ways and what is up for each: as in solyLampShadow (lighting.glsl).
void RaylibRenderer::begin_lamp_side(int row, int side, Vector3 lamp, float range, bool cleared) const
{
    static constexpr std::array<Vector3, 6> kWays{ { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } } };
    Vector3 const up = side == 2 || side == 3 ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
    rlDrawRenderBatchActive();
    rlViewport(side * kLampSide, row * kLampSide, kLampSide, kLampSide);
    rlScissor(side * kLampSide, row * kLampSide, kLampSide, kLampSide);
    if (cleared)
        rlClearScreenBuffers();
    rlSetMatrixModelview(MatrixLookAt(lamp, Vector3Add(lamp, kWays[static_cast<std::size_t>(side)]), up));
    double const near = 2.0, wide = 1.0 / (1.0 - 8.0 / kLampSide);
    rlSetMatrixProjection(MatrixPerspective(2.0 * std::atan(wide), 1.0, near, std::max(static_cast<double>(range), near * 2.0)));
}

RaylibRenderer::LampPart RaylibRenderer::whole_lamp_side()
{
    return { 0, 0, kLampSide, kLampSide };
}

RaylibRenderer::LampPart RaylibRenderer::lamp_part_of(int side, glm::vec3 way, float radius)
{
    std::size_t const axis = static_cast<std::size_t>(side / 2);
    glm::vec3 ahead(0.0f);
    ahead[static_cast<int>(axis)] = side % 2 == 0 ? 1.0f : -1.0f;
    glm::vec3 const up = axis == 1 ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    float const deep = glm::dot(way, ahead), close = deep - radius, far = deep + radius;
    // Around the lamp, or nearly: anywhere.
    if (close < radius * 0.05f + 1.0f)
        return whole_lamp_side();
    // As in begin_lamp_side: a little wider than a quarter turn.
    constexpr float kWide = 1.0f - 8.0f / static_cast<float>(kLampSide);
    auto const pixel = [](float slope) { return (slope * kWide * 0.5f + 0.5f) * static_cast<float>(kLampSide); };
    auto const within = [](float at) { return std::clamp(static_cast<int>(at), 0, kLampSide); };
    auto const span = [&](float across, int& from, int& to) {
        float const low = across - radius, high = across + radius;
        from = within(std::floor(pixel(low / (low < 0.0f ? close : far))) - 2.0f);
        to = within(std::ceil(pixel(high / (high > 0.0f ? close : far))) + 2.0f);
    };
    LampPart part;
    span(glm::dot(way, glm::cross(ahead, up)), part.left, part.right);
    span(glm::dot(way, up), part.low, part.high);
    return part;
}

void RaylibRenderer::keep_to_lamp_part(int row, int side, LampPart part) const
{
    rlDrawRenderBatchActive();
    rlScissor(side * kLampSide + part.left, row * kLampSide + part.low, std::max(part.right - part.left, 0), std::max(part.high - part.low, 0));
}

bool RaylibRenderer::copy_lamp_side(int place, int row, int side, bool keep, LampPart part) const
{
    constexpr int kColumns = 4;
    rlDrawRenderBatchActive();
    if (_lamp_stills.id == 0) {
        bool const made = make_shadow_target(_lamp_stills, kLampSide * kColumns, kLampSide * (kLampStills / kColumns));
        rlEnableFramebuffer(_lamp_shadows.id);
        if (!made)
            return false;
    }
    if (part.empty())
        return true;
    int const x = place % kColumns * kLampSide + part.left, y = place / kColumns * kLampSide + part.low;
    int const to_x = side * kLampSide + part.left, to_y = row * kLampSide + part.low;
    int const wide = part.right - part.left, high = part.high - part.low;
    // It stops a copy too. What rlgl calls the sizes goes as it is to GL, for which they are the other corners.
    rlDisableScissorTest();
    rlBindFramebuffer(RL_READ_FRAMEBUFFER, keep ? _lamp_shadows.id : _lamp_stills.id);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, keep ? _lamp_stills.id : _lamp_shadows.id);
    constexpr int kDepth = 0x100; // GL_DEPTH_BUFFER_BIT
    if (keep)
        rlBlitFramebuffer(to_x, to_y, to_x + wide, to_y + high, x, y, x + wide, y + high, kDepth);
    else
        rlBlitFramebuffer(x, y, x + wide, y + high, to_x, to_y, to_x + wide, to_y + high, kDepth);
    rlEnableFramebuffer(_lamp_shadows.id);
    rlEnableScissorTest();
    return true;
}

void RaylibRenderer::end_lamp_shadows() const
{
    rlDrawRenderBatchActive();
    rlDisableScissorTest();
    rlDisableDepthTest();
    rlSetMatrixModelview(_before_lamps_view);
    rlSetMatrixProjection(_before_lamps_projection);
    EndTextureMode();
    _depth_pass = false;
}

bool RaylibRenderer::begin_shadow_cutout() const
{
    if (!_depth_pass || _cutout_shader.id == 0)
        return false;
    rlDrawRenderBatchActive();
    BeginShaderMode(_cutout_shader);
    return true;
}

void RaylibRenderer::end_shadow_cutout() const
{
    rlDrawRenderBatchActive();
    EndShaderMode();
}

void RaylibRenderer::set_close_on_escape(bool enabled) const
{
    SetExitKey(enabled ? KEY_ESCAPE : KEY_NULL);
}

int RaylibRenderer::ball_detail(float radius_in_pixels)
{
    // Between two corners, a side is that far inside the circle: r (1 - cos(pi / n)).
    float const sides = 3.1416f * std::sqrt(std::max(radius_in_pixels, 0.0f) * 2.0f);
    int detail = 0;
    while (detail + 1 < kBallDetails && static_cast<float>(8 << detail) < sides)
        ++detail;
    return detail;
}

void RaylibRenderer::draw_sphere(Vector3 center, float radius, ::Color color, float specular,
    components3d::Material const* material, int detail) const
{
    Matrix const transform = MatrixMultiply(
        MatrixScale(radius, radius, radius),
        MatrixTranslate(center.x, center.y, center.z));
    draw_primitive(_sphere_meshes[static_cast<std::size_t>(detail)], transform, color, ::WHITE, 0.0f, specular, material);
}

void RaylibRenderer::draw_cube(Matrix const& transform, ::Color color, float specular,
    components3d::Material const* material, components3d::Surface surface) const
{
    draw_primitive(_cube_mesh, transform, color, ::WHITE, 0.0f, specular, material, surface);
}

void RaylibRenderer::draw_relief(Mesh const& mesh, Matrix const& transform, ::Color color, float specular, components3d::Surface surface) const
{
    draw_primitive(mesh, transform, color, ::WHITE, 0.0f, specular, nullptr, surface);
}

bool RaylibRenderer::draw_instanced(Mesh const& mesh, Matrix const* transforms, int count, ::Color color,
    float specular, components3d::Surface surface) const
{
    if (!_meshes_loaded || !_library.ok())
        return false;
    ShaderLibrary::Program& program = _depth_pass ? _library.depth_instanced() : _library.lit_instanced();
    if (!program.ok)
        return false;
    if (count <= 0)
        return true;
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    _mesh_material.shader = program.shader;
    _library.prepare(program, false, 0.0f, ::WHITE, specular, nullptr, surface);
    _library.prepare_instanced(program, false);
    DrawMeshInstanced(mesh, _mesh_material, transforms, count);
    return true;
}

void RaylibRenderer::draw_cubes_depth(Matrix const* transforms, int count) const
{
    // Drawn one by one then, by a shader whose depth isn't the same to the bit.
    if (!_library.lit_instanced().ok)
        return;
    bool const depth_pass = std::exchange(_depth_pass, true);
    rlDrawRenderBatchActive();
    rlColorMask(false, false, false, false);
    draw_instanced(_cube_mesh_instanced, transforms, count, ::WHITE, 0.0f);
    rlColorMask(true, true, true, true);
    _depth_pass = depth_pass;
}

bool RaylibRenderer::draw_cubes_instanced(Matrix const* transforms, int count, ::Color color, float specular,
    components3d::Surface surface) const
{
    return draw_instanced(_cube_mesh_instanced, transforms, count, color, specular, surface);
}

bool RaylibRenderer::draw_spheres_instanced(Matrix const* transforms, int count, ::Color color, float specular, int detail) const
{
    return draw_instanced(_sphere_meshes_instanced[static_cast<std::size_t>(detail)], transforms, count, color, specular);
}

void RaylibRenderer::draw_plane(Matrix const& transform, ::Color color, ::Color checker_color, float tile_size,
    float specular, components3d::Material const* material, components3d::Surface surface) const
{
    draw_primitive(_plane_mesh, transform, color, checker_color, tile_size, specular, material, surface);
}

void RaylibRenderer::set_cursor_mode(WindowInfo::CursorMode mode) const
{
    switch (mode) {
        case WindowInfo::CursorMode::Visible: EnableCursor(); break;
        case WindowInfo::CursorMode::Hidden:  HideCursor(); break;
        case WindowInfo::CursorMode::Locked:  DisableCursor(); break;
    }
}

void RaylibRenderer::set_fullscreen(bool fullscreen) const
{
    if (fullscreen == IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
        return;
    ToggleBorderlessWindowed();
    // raylib keeps it over all the others: Alt Tab would show nothing.
    if (fullscreen)
        ClearWindowState(FLAG_WINDOW_TOPMOST);
}

void RaylibRenderer::set_vsync(bool vsync) const
{
    if (vsync)
        SetWindowState(FLAG_VSYNC_HINT);
    else
        ClearWindowState(FLAG_VSYNC_HINT);
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
void RaylibRenderer::draw_ui_overlay(UiOverlay const& overlay) const
{
    if (overlay.draws.empty())
        return;

    auto const& atlas = overlay.atlas;
    if (atlas.version != _ui_atlas_version
        && atlas.pixels.size() == static_cast<std::size_t>(atlas.width) * static_cast<std::size_t>(atlas.height) * 4) {
        if (_ui_atlas.id != 0)
            UnloadTexture(_ui_atlas);
        Image const image{
            .data = const_cast<std::uint8_t *>(atlas.pixels.data()), // only read
            .width = atlas.width,
            .height = atlas.height,
            .mipmaps = 1,
            .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
        };
        _ui_atlas = LoadTextureFromImage(image);
        SetTextureFilter(_ui_atlas, TEXTURE_FILTER_BILINEAR);
        _ui_atlas_version = atlas.version;
    }
    if (_ui_atlas.id == 0)
        return;

    // Its triangles wind both ways.
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    for (UiOverlay::Draw const& draw : overlay.draws) {
        int const left = static_cast<int>(std::max(draw.clip.x, 0.0f));
        int const top = static_cast<int>(std::max(draw.clip.y, 0.0f));
        int const width = static_cast<int>(draw.clip.z) - left;
        int const height = static_cast<int>(draw.clip.w) - top;
        if (width <= 0 || height <= 0)
            continue;

        BeginScissorMode(left, top, width, height);
        auto begin = [&] {
            rlBegin(RL_TRIANGLES);
            rlSetTexture(_ui_atlas.id);
        };
        begin();
        for (std::uint32_t i = 0; i + 2 < draw.index_count; i += 3) {
            // A full batch is drawn, and what was begun with it.
            if (rlCheckRenderBatchLimit(3))
                begin();
            for (std::uint32_t corner = 0; corner < 3; ++corner) {
                auto const& vertex = overlay.vertices[overlay.indices[draw.first_index + i + corner]];
                rlColor4ub(static_cast<unsigned char>(vertex.rgba & 0xFF),
                    static_cast<unsigned char>((vertex.rgba >> 8) & 0xFF),
                    static_cast<unsigned char>((vertex.rgba >> 16) & 0xFF),
                    static_cast<unsigned char>(vertex.rgba >> 24));
                rlTexCoord2f(vertex.uv.x, vertex.uv.y);
                rlVertex2f(vertex.position.x, vertex.position.y);
            }
        }
        rlEnd();
        EndScissorMode();
    }
    rlSetTexture(0);
    rlEnableBackfaceCulling();
}
#endif

void RaylibRenderer::close_window()
{
    unload_all();
#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (_ui_atlas.id != 0) {
        UnloadTexture(_ui_atlas);
        _ui_atlas = Texture2D{};
        _ui_atlas_version = 0;
    }
#endif
    if (_meshes_loaded) {
        for (std::array<Mesh, kBallDetails>* meshes : { &_sphere_meshes, &_sphere_meshes_instanced })
            for (Mesh& mesh : *meshes)
                UnloadMesh(mesh);
        UnloadMesh(_cube_mesh);
        UnloadMesh(_plane_mesh);
        UnloadMesh(_cube_mesh_instanced);
        // Not UnloadMaterial: it would also unload the material's shader
        // (a ShaderLibrary one), which the library releases itself — once.
        MemFree(_mesh_material.maps);
        if (_cutout_shader.id != 0)
            UnloadShader(_cutout_shader);
        UnloadTexture(_soft_spot);
        _soft_spot = Texture2D{};
        _cutout_shader = Shader{};
        _meshes_loaded = false;
    }
    for (RenderTexture2D* target : { &_shadow_target, &_still_shadows, &_lamp_shadows, &_lamp_stills })
        if (target->id != 0) {
            rlUnloadTexture(target->depth.id);
            rlUnloadFramebuffer(target->id);
            *target = RenderTexture2D{};
        }
    _effects.shutdown();
    _library.shutdown();
    CloseAudioDevice();
    CloseWindow();
}

bool RaylibRenderer::should_close() const
{
    return WindowShouldClose();
}

} // namespace renderer
