#pragma once

#include "graphics/IRenderer.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/WindowInfo.hpp"
#include "ecs/ISystem.hpp"
#include <raylib.h>
#include <unordered_map>
#include <memory>
#include <raylib.h>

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

private:
    struct LoadedModel {
        Model model{};
        ModelAnimation *animations = nullptr;
        int animation_count = 0;
        bool skinned = false;
        float radius = 0.0f;
    };

    void unload_all();
    void load_model(AssetId id, std::string const& path);

    // GPU resources, so they can only exist while the window (and its GL
    // context) does: created in init_window, released in close_window.
    // mutable because init_window is const, like the rest of this
    // class's lifecycle hooks the render systems reach through a const
    // reference.
    mutable Mesh _sphere_mesh{};
    mutable Material _mesh_material{};
    mutable bool _meshes_loaded = false;

    // Assigned to every material of a skinned model: applies the bone
    // matrices on the GPU, so posing a model costs one matrix per bone
    // instead of re-skinning every vertex on the CPU. If it fails to
    // compile, _gpu_skinning stays false and posing falls back to raylib's
    // CPU skinning (correct, just slower).
    mutable Shader _skinning_shader{};
    mutable bool _gpu_skinning = false;

    std::unordered_map<AssetId, LoadedModel> _models;

    std::unordered_map<AssetId, Texture2D> _textures;
    std::unordered_map<AssetId, Font> _fonts;
    std::unordered_map<AssetId, Sound> _sounds;
    std::unordered_map<AssetId, Music> _musics;
    std::unordered_map<AssetId, Shader> _shaders;
};

} // namespace renderer
