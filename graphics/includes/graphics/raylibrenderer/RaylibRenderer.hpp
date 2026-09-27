#pragma once

#include "graphics/IRenderer.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/WindowInfo.hpp"
#include "ecs/ISystem.hpp"
#include <raylib.h>
#include <unordered_map>
#include <memory>
#include <vector>

namespace renderer {

class RaylibRenderer : public IRenderer {
public:
    RaylibRenderer() = default;
    ~RaylibRenderer() override;

    std::unique_ptr<ecs::ISystem> get_init_window_system() const override;
    std::unique_ptr<ecs::ISystem> get_close_window_system() override;
    std::unique_ptr<ecs::ISystem> get_render_system() const override;
    std::unique_ptr<ecs::ISystem> get_input_system() const override;
    std::unique_ptr<ecs::ISystem> get_audio_system() const override;
    std::unique_ptr<ecs::ISystem> get_load_assets_system() override;

    // Called only by the system returned by get_load_assets_system() above,
    // with what AssetStore::take_pending() returned — a self-contained
    // snapshot, not a live reference into the store, since take_pending()
    // is itself the one locked call across that boundary.
    void load_assets(std::vector<std::pair<AssetId, assets::AssetVariant>> const& pending);

    // Accès pour les systèmes de rendu (lecture seule)
    const Texture2D* get_texture(AssetId id) const;
    const Font* get_font(AssetId id) const;
    const Sound* get_sound(AssetId id) const;
    const Music* get_music(AssetId id) const;

    // Appelés uniquement par les systèmes renvoyés ci-dessus, sur le thread
    // qui possède le contexte raylib.
    void init_window(int width, int height, const std::string& title) const;
    void set_cursor_mode(WindowInfo::CursorMode mode) const;
    void set_close_on_escape(bool enabled) const;
    // Releases every loaded asset (while the GL context and audio device
    // still exist — unloading GPU resources after CloseWindow() would talk
    // to a dead context), then closes the audio device and the window.
    void close_window();
    bool should_close() const;

    // Draws model asset `id` with `transform` (render space, already
    // including the entity's placement). With clip >= 0 and a skinned
    // model, first poses it at that animation clip's frame for `time`
    // seconds (looping or clamped) — every entity gets its own pose even
    // though they all share the one loaded Model, since it's re-posed
    // right before each draw. clip < 0 draws the bind pose.
    void draw_model(AssetId id, Matrix const& transform, ::Color tint, int clip, float time, bool looping) const;

    // Half the model's footprint on the ground plane (model space, before
    // any scaling) — 0 if it isn't loaded (yet). For blob shadows.
    float model_radius(AssetId id) const;

    // Draws _sphere_mesh (uploaded to the GPU once, in init_window)
    // scaled/translated into place, instead of raylib's DrawSphere —
    // which re-tessellates 16x16 rings/slices on the CPU, with a sin/cos
    // per vertex, into the immediate-mode batch every single call.
    // Measured at 500 spheres: 34.5ms/frame for DrawSphere vs 1.8ms here.
    void draw_sphere(Vector3 center, float radius, ::Color color) const;

    // A unit cube (centered, 1x1x1) / unit ground plane (centered, 1x1,
    // lying in XZ facing +Y) with `transform` applied — both GPU-resident
    // meshes, like the sphere, so they go through the same lit shader.
    // tile_size > 0 on the plane paints a world-space checkerboard.
    void draw_cube(Matrix const& transform, ::Color color) const;
    void draw_plane(Matrix const& transform, ::Color color, ::Color checker_color, float tile_size) const;

    // This frame's lights, in render space, as RaylibRenderSystem gathers
    // them from components3d::Light. Uploaded once per frame, before any
    // 3D draw.
    static constexpr int kMaxLights = 8;
    struct SceneLighting {
        struct Light {
            bool directional = true;
            Vector3 color{};        // already multiplied by intensity
            Vector3 direction{};    // directional: direction the rays travel
            Vector3 position{};     // point
            float range = 0.0f;     // point
        };
        Vector3 ambient{ 1.0f, 1.0f, 1.0f };
        std::vector<Light> lights; // at most kMaxLights used
    };
    void set_lighting(SceneLighting const& lighting) const;

    // Recompiles the lit shader if its files changed on disk since they
    // were last loaded (checked at most twice a second) and swaps it in
    // everywhere; on a compile error, keeps the running one. Called once
    // per frame by the render system. In Debug builds the files are the
    // source tree's graphics/shaders/, so saving one there is enough.
    void reload_shaders_if_changed() const;

private:
    struct LoadedModel {
        Model model{};
        ModelAnimation *animations = nullptr;
        int animation_count = 0;
        bool skinned = false;
        float radius = 0.0f;

        // GPU skinning only — every frame of every clip, posed once at load
        // (bone_count matrices per frame, clips back to back;
        // clip_first_frame[c] is where clip c starts, -1 if it doesn't fit
        // the skeleton). Posing an entity is then just pointing each mesh's
        // boneMatrices at the right frame: no per-draw bone math at all.
        int bone_count = 0;
        std::vector<Matrix> pose_cache;
        std::vector<int> clip_first_frame;
        std::vector<Matrix> bind_pose; // bone_count identities
        // Each mesh's own boneMatrices array (raylib frees it in
        // UnloadMesh), put back before unloading since draws repoint them.
        std::vector<Matrix *> own_bone_matrices;
    };

    void unload_all();
    void load_model(AssetId id, std::string const& path);

    // GPU resources, so they can only exist while the window (and its GL
    // context) does: created in init_window, released in close_window.
    // mutable because init_window is const, like the rest of this
    // class's lifecycle hooks the render systems reach through a const
    // reference.
    mutable Mesh _sphere_mesh{};
    mutable Mesh _cube_mesh{};
    mutable Mesh _plane_mesh{};
    mutable Material _mesh_material{};
    mutable bool _meshes_loaded = false;

    // The one shader every 3D thing is drawn with (primitives, planes,
    // every material of every loaded model): diffuse lighting from
    // SceneLighting, optional world-space checkerboard, and GPU skinning
    // (bone matrices applied in the vertex shader, so posing a model costs
    // one matrix per bone instead of re-skinning every vertex on the CPU).
    // If it fails to compile, _lit stays false: everything falls back to
    // raylib's default (unlit) shader and skinned models to CPU skinning.
    mutable Shader _lit_shader{};
    mutable bool _lit = false;

    // Uniform locations in _lit_shader, and the last values set for the
    // per-draw ones, so a draw only touches them when they change.
    struct LitUniforms {
        int use_skinning = -1;
        int checker_tile = -1;
        int checker_color = -1;
        int ambient = -1;
        int light_count = -1;
        int light_directional = -1;
        int light_color = -1;
        int light_direction = -1;
        int light_position = -1;
        int light_range = -1;
    };
    mutable LitUniforms _lit_locs{};
    mutable int _current_use_skinning = -1;
    mutable float _current_checker_tile = -1.0f;

    // Per-draw uniforms (no-ops without _lit).
    void set_use_skinning(bool skinning) const;
    void set_checker(float tile_size, ::Color checker_color) const;

    // Compiles lit.vs/lit.fs from the shader directory; false (with a log
    // line) if a file is missing or doesn't compile.
    bool compile_lit_from_files(Shader &out) const;
    // Makes `shader` the lit shader: uniform locations, the primitives'
    // material, and a reset of the per-draw uniform caches.
    void adopt_lit_shader(Shader shader) const;

    // Hot reload bookkeeping: the files' modification times as of their
    // last load, and when to look at them next.
    mutable long _lit_vertex_mtime = 0;
    mutable long _lit_fragment_mtime = 0;
    mutable double _next_shader_check = 0.0;

    std::unordered_map<AssetId, LoadedModel> _models;

    std::unordered_map<AssetId, Texture2D> _textures;
    std::unordered_map<AssetId, Font> _fonts;
    std::unordered_map<AssetId, Sound> _sounds;
    std::unordered_map<AssetId, Music> _musics;
    std::unordered_map<AssetId, Shader> _shaders;
};

} // namespace renderer
