#pragma once

#include <glm/glm.hpp>
#include "animation/Pose.hpp"
#include "graphics/IRenderer.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/UiOverlay.hpp"
#include "components/components2d.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "graphics/raylibrenderer/RaylibSpeaker.hpp"
#include "graphics/raylibrenderer/ScreenEffects.hpp"
#include "graphics/raylibrenderer/ShaderLibrary.hpp"
#include "ecs/ISystem.hpp"
#include <array>
#include <chrono>
#include <raylib.h>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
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
    void draw_loading() const override;
    // The picture of components3d::Particles::Shape::Soft, made the first time.
    unsigned int soft_spot() const;
    // Between two steps of something long: the same, when the last one is old.
    void answer_while_loading() const;

    // Called only by the system returned by get_load_assets_system() above,
    // with what AssetStore::take_pending() returned — a self-contained
    // snapshot, not a live reference into the store, since take_pending()
    // is itself the one locked call across that boundary.
    void load_assets(std::vector<std::pair<AssetId, assets::AssetVariant>> const& pending);

    // Accès pour les systèmes de rendu (lecture seule)
    // A TextureAsset's texture, or a RenderTargetAsset's color texture.
    const Texture2D* get_texture(AssetId id) const;
    // A RenderTargetAsset's render texture, nullptr for anything else.
    RenderTexture2D const* get_target(AssetId id) const;
    const Font* get_font(AssetId id) const;
    // The same as get_texture, to be drawn at another size than its own: smooth
    // from then on, wherever it is drawn.
    const Texture2D* get_smooth_texture(AssetId id) const;
    RaylibSpeaker& speaker() const { return _speaker; }
    const Music* get_music(AssetId id) const;

    // Appelés uniquement par les systèmes renvoyés ci-dessus, sur le thread
    // qui possède le contexte raylib.
    void init_window(int width, int height, const std::string& title, bool resizable) const;
    // Pixels between two characters, on the screen.
    static constexpr float kTextSpacing = 1.0f;
    // What components2d::Text takes on the screen, unscaled.
    glm::vec2 measure_text(components2d::Text const& text) const;
    void set_cursor_mode(WindowInfo::CursorMode mode) const;
    void set_fullscreen(bool fullscreen) const;
    void set_vsync(bool vsync) const;
    void set_close_on_escape(bool enabled) const;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    // A tool's interface, over the finished frame (see UiOverlay). Between
    // BeginDrawing and EndDrawing, outside of any 2D/3D mode.
    void draw_ui_overlay(UiOverlay const& overlay) const;
#endif
    // Releases every loaded asset (while the GL context and audio device
    // still exist — unloading GPU resources after CloseWindow() would talk
    // to a dead context), then closes the audio device and the window.
    void close_window();
    bool should_close() const;

    // --- 3D drawing ---
    // Every draw below uses the lit shader, or `material`'s shader when
    // one is given (falling back to lit if it isn't usable) — or, between
    // begin_shadow_pass and end_shadow_pass, the depth-only one. A
    // material's texture, if it has one, replaces the surface's.

    // Draws model asset `id` with `transform` (render space, already
    // including the entity's placement). With clip >= 0 and a skinned
    // model, poses it at that animation clip's frame for `time` seconds
    // (looping or clamped) — every entity gets its own pose even though
    // they all share the one loaded Model, since it's re-posed right
    // before each draw. clip < 0 draws the bind pose. `pose`, if it has
    // what to draw, is shown instead of the clip. `colors`: instead of its
    // materials' own.
    void draw_model(AssetId id, Matrix const& transform, ::Color tint, int clip, float time, bool looping,
        float specular = 1.0f, components3d::Material const* material = nullptr, components3d::Pose const* pose = nullptr,
        components3d::MaterialColors const* colors = nullptr) const;
    // The same over all that is drawn, in one color (components3d::Highlight).
    void draw_highlight(AssetId id, Matrix const& transform, Color const& color, int clip, float time, bool looping, components3d::Pose const* pose) const;

    // Half the model's footprint on the ground plane (model space, before
    // any scaling) — 0 if it isn't loaded (yet). For blob shadows.
    float model_radius(AssetId id) const;
    // The model's bind-pose bounds (model space); false if it isn't loaded
    // (yet). For renderer::SceneOccluders.
    bool model_bounds(AssetId id, glm::vec3& low, glm::vec3& high) const;

    // GPU-resident unit meshes (a radius-1 sphere; a centered 1x1x1 cube;
    // its faces textured upright, as seen from outside, the top and bottom
    // with the image's top toward -z / +z, i.e. away from the front face;
    // a centered 1x1 ground plane lying in XZ, facing +Y) drawn with
    // `transform`/placement. Uploaded once in init_window, instead of
    // raylib's DrawSphere & co. re-tessellating on the CPU every call
    // (measured at 500 spheres: 34.5ms/frame for DrawSphere vs 1.8ms).
    // tile_size > 0 on the plane paints a world-space checkerboard.
    // `specular` scales the scene's highlights on that surface (0 = matte).
    // `detail`: 0 to kBallDetails - 1, twice as many sides each time (ball_detail).
    static constexpr int kBallDetails = 5;
    // The fewest sides for its edge to be off by less than a quarter of a pixel.
    static int ball_detail(float radius_in_pixels);
    void draw_sphere(Vector3 center, float radius, ::Color color, float specular = 1.0f,
        components3d::Material const* material = nullptr, int detail = 0) const;
    void draw_cube(Matrix const& transform, ::Color color, float specular = 1.0f,
        components3d::Material const* material = nullptr, components3d::Surface surface = components3d::Surface::Flat) const;
    void draw_plane(Matrix const& transform, ::Color color, ::Color checker_color, float tile_size,
        float specular = 0.0f, components3d::Material const* material = nullptr,
        components3d::Surface surface = components3d::Surface::Flat) const;

    // Many copies of the unit cube / unit sphere above in one draw call,
    // each placed by its own transform (unit sphere: scale by the radius,
    // then move to the center), all the same color: crates, walls,
    // bullets. False when instanced shaders aren't available — then draw
    // them one by one with draw_cube / draw_sphere. Also in the shadow
    // pass.
    bool draw_cubes_instanced(Matrix const* transforms, int count, ::Color color, float specular = 1.0f,
        components3d::Surface surface = components3d::Surface::Flat) const;
    // Cubes again, their depth only, before they are drawn for real.
    void draw_cubes_depth(Matrix const* transforms, int count) const;
    bool draw_spheres_instanced(Matrix const* transforms, int count, ::Color color, float specular = 1.0f, int detail = 0) const;

    // One entity's draw of a model, as draw_model takes it.
    struct ModelInstance {
        Matrix transform;
        ::Color tint;
        int clip;
        float time;
        bool looping;
    };
    // Every instance of model `id` in one draw call per mesh, skinned ones
    // posed by the GPU from the model's pose texture (every frame of every
    // clip, uploaded at load) — no bone matrices uploaded per entity. No
    // Material. False when that isn't possible (model not loaded, no
    // instanced shader, CPU skinning): then draw them one by one with
    // draw_model. Also in the shadow pass.
    bool draw_models_instanced(AssetId id, ModelInstance const* instances, int count, float specular = 1.0f) const;

    // This frame's lights, camera position, fog, time and shadow map, for
    // every shader. Call once per frame, after the shadow pass (it fills
    // in the shadow part) and before the main 3D pass.
    void set_scene(SceneUniforms const& scene) const;
    void load_surface_pictures(std::string const& dir) const;

    ScreenEffects& effects() const { return _effects; }

    // The render target being drawn into (0: the screen). A material
    // texture showing that very target is left out of the draw — a
    // texture can't be read while it's being written.
    void set_current_target(AssetId id) const { _current_target = id.value(); }

    // Renders depth from `light_direction` (render space) into the shadow
    // map, over `area` world units centered on `focus`: call it, draw
    // everything that should cast a shadow with the draw_* functions
    // above, then end_shadow_pass. False (nothing to end) if shadows
    // can't be rendered.
    // Within a shadow pass, before anything is drawn. What is drawn between the
    // first two is kept; the third puts what was kept in the shadow map. False:
    // nothing can be kept.
    bool begin_still_shadows() const;
    void end_still_shadows() const;
    bool put_still_shadows() const;
    // A mesh of the caller's (components3d::Relief).
    void draw_relief(Mesh const& mesh, Matrix const& transform, ::Color color, float specular, components3d::Surface surface) const;
    bool begin_shadow_pass(Vector3 focus, Vector3 light_direction, float area) const;
    // `shadow_light`: index of the casting light in scene.lights.
    void end_shadow_pass(SceneUniforms& scene, int shadow_light) const;
    // Between the two: for quads pushed through rlgl's batch (billboards),
    // which then cast where their texture times color has an alpha over
    // one half. False (draw nothing) if that shader couldn't be built.
    bool begin_shadow_cutout() const;

    // The shadows of the lamps (Light::shadows), kept from one frame to the next. First
    // room for that many lamps: false if what was kept is lost. Then, between begin and
    // end, for each lamp (`row`) and each of its six sides to make again, what is
    // around it, with the draw_* functions. begin: false if not possible.
    bool room_for_lamp_shadows(int lamps) const;
    bool begin_lamp_shadows() const;
    // `cleared`: with nothing on it yet, else as it was.
    void begin_lamp_side(int row, int side, Vector3 lamp, float range, bool cleared = true) const;
    // Part of a side, in its pixels: from the first to past the last, none if it is empty.
    struct LampPart {
        int left = 0, low = 0, right = 0, high = 0;
        bool empty() const { return right <= left || high <= low; }
    };
    static LampPart whole_lamp_side();
    // Where a ball shows on a side at most: `way`, from the lamp to its middle.
    static LampPart lamp_part_of(int side, glm::vec3 way, float radius);
    // What is drawn next only goes there.
    void keep_to_lamp_part(int row, int side, LampPart part) const;
    void end_lamp_shadows() const;
    // The side being drawn, kept apart in one of kLampStills places, or put back from
    // there over all of it: what doesn't move, to draw only the rest again. False if
    // there is no room for them.
    static constexpr int kLampStills = 24;
    bool keep_lamp_side(int place, int row, int side) const { return copy_lamp_side(place, row, side, true, whole_lamp_side()); }
    bool put_lamp_side(int place, int row, int side, LampPart part) const { return copy_lamp_side(place, row, side, false, part); }
    unsigned int lamp_shadow_map() const { return _lamp_shadows.depth.id; } // SceneUniforms::lamp_shadow_map
    void end_shadow_cutout() const;

    // Recompiles any shader whose files changed on disk (checked at most
    // twice a second) and swaps it in everywhere; on a compile error,
    // keeps the running one. Called once per frame by the render system.
    // In Debug builds the engine's shader files are the source tree's
    // graphics/shaders/, so saving one there is enough.
    void reload_shaders_if_changed() const;

private:
    struct LoadedModel {
        Model model{};
        ModelAnimation *animations = nullptr;
        int animation_count = 0;
        bool skinned = false;
        float radius = 0.0f;
        glm::vec3 low{ 0.0f };
        glm::vec3 high{ 0.0f };

        // GPU skinning only — every frame of every clip, posed once at load
        // (bone_count matrices per frame, clips back to back;
        // clip_first_frame[c] is where clip c starts, -1 if it doesn't fit
        // the skeleton). Posing an entity is then just pointing each mesh's
        // boneMatrices at the right frame: no per-draw bone math at all.
        int bone_count = 0;
        std::vector<Matrix> pose_cache;
        std::vector<int> clip_first_frame;
        std::vector<Matrix> bind_pose; // bone_count identities
        // The same poses on the GPU, for instanced draws: pose_cache then
        // bind_pose, each matrix 4 RGBA32F texels (its columns), rows of
        // kPoseTextureWidth texels. 0: none (static model, or no shader).
        unsigned int pose_texture = 0;
        // Where bind_pose starts in it, in matrices.
        int bind_pose_index = 0;
        // Each mesh's own boneMatrices array (raylib frees it in
        // UnloadMesh), put back before unloading since draws repoint them.
        std::vector<Matrix *> own_bone_matrices;
        // All its meshes as one, whatever their materials: a shadow has no
        // color. No vertex: they couldn't be, or there is only one.
        Mesh whole{};
        Matrix *whole_bone_matrices = nullptr; // its own, as above
    };

    void unload_all();
    void load_model(AssetId id, std::string const& path, float smooth);

    // The program a draw should use (see the 3D drawing section above);
    // nullptr: skip the draw (shadow pass without a depth shader).
    ShaderLibrary::Program* program_for(components3d::Material const* material) const;
    void draw_primitive(Mesh const& mesh, Matrix const& transform, ::Color color, ::Color checker_color,
        float tile_size, float specular, components3d::Material const* material,
        components3d::Surface surface = components3d::Surface::Flat) const;
    bool draw_instanced(Mesh const& mesh, Matrix const* transforms, int count, ::Color color, float specular,
        components3d::Surface surface = components3d::Surface::Flat) const;
    // The first bone matrix of the pose a draw of `loaded` shows (an index
    // into pose_cache, in matrices); -1: the bind pose.
    static int pose_offset(LoadedModel const& loaded, int clip, float time, bool looping);
    bool ensure_shadow_target() const;
    static bool make_shadow_target(RenderTexture2D& target, int width, int height);
    // The texture `material` puts on a surface; nullptr for none (or one
    // not loaded yet, or the target being rendered into).
    Texture2D const* material_texture(components3d::Material const* material) const;

    mutable std::size_t _current_target = 0;
    mutable ScreenEffects _effects;
    mutable float _shadow_area = 0.0f;

    // GPU resources, so they can only exist while the window (and its GL
    // context) does: created in init_window (the shadow map on first use),
    // released in close_window. mutable because init_window and the draw
    // calls are const, like the rest of this class's hooks the render
    // systems reach through a const reference.
    mutable std::array<Mesh, kBallDetails> _sphere_meshes{};
    mutable Mesh _cube_mesh{};
    mutable Mesh _plane_mesh{};
    // The same sphere and cube again, for instanced draws only: those
    // leave the per-instance attribute enabled on the mesh's vertex array,
    // which one-by-one draws mustn't see.
    mutable std::array<Mesh, kBallDetails> _sphere_meshes_instanced{};
    mutable Mesh _cube_mesh_instanced{};
    // draw_models_instanced's per-instance matrices, kept for their storage.
    mutable std::vector<Matrix> _instance_matrices;
    // draw_model's, from a Pose.
    mutable std::vector<Matrix> _pose_matrices;
    mutable Material _mesh_material{};
    mutable Shader _default_shader{};
    // rlgl's default vertex stage, a fragment stage discarding what's
    // mostly transparent: billboards in the shadow pass.
    mutable Shader _cutout_shader{};
    mutable Texture2D _soft_spot{};
    mutable bool _meshes_loaded = false;

    mutable ShaderLibrary _library;

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // UiOverlay::atlas as uploaded, and which version of it.
    mutable Texture2D _ui_atlas{};
    mutable std::uint64_t _ui_atlas_version = 0;
#endif

    mutable RenderTexture2D _shadow_target{};
    mutable RenderTexture2D _lamp_shadows{};
    mutable RenderTexture2D _lamp_stills{};
    bool copy_lamp_side(int place, int row, int side, bool keep, LampPart part) const;
    mutable Matrix _before_lamps_view{}, _before_lamps_projection{};
    mutable RenderTexture2D _still_shadows{}; // of what doesn't move, kept from one frame to the next
    mutable Matrix _light_view_projection{};
    mutable bool _depth_pass = false;
    mutable bool _highlight_pass = false;

    std::unordered_map<AssetId, LoadedModel> _models;

    std::unordered_map<AssetId, Texture2D> _textures;
    std::unordered_map<AssetId, RenderTexture2D> _targets;
    std::unordered_map<AssetId, Font> _fonts;
    mutable std::unordered_set<AssetId> _smoothed;
    mutable RaylibSpeaker _speaker;
    std::unordered_map<AssetId, Music> _musics;
    mutable std::chrono::steady_clock::time_point _loading_drawn{};
};

} // namespace renderer
