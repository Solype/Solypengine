#pragma once

#include "graphics/RenderId.hpp"
#include "graphics/components3d.hpp"
#include <raylib.h>
#include <array>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace renderer {

// Per-frame values every 3D shader receives — lit, custom and depth —
// each only if that shader declares the uniform. Everything is in render
// space (Y up).
struct SceneUniforms {
    static constexpr int kMaxLights = 8;
    // Of the lamps with shadows (Light::shadows), one row each in their map, six sides across.
    static constexpr int kMaxLampShadows = kMaxLights;

    // Matches LIGHT_* in lit.fs.
    enum class LightType { Directional = 0, Point = 1, Spot = 2 };
    struct Light {
        LightType type = LightType::Directional;
        Vector3 color{};        // already multiplied by intensity
        Vector3 direction{};    // directional/spot: direction the light travels
        Vector3 position{};     // point/spot
        float range = 0.0f;     // point/spot
        float inner_cos = 1.0f; // spot: full strength inside this cone
        float outer_cos = 0.0f; // spot: nothing outside this one
        bool stopped = false;   // point/spot: by what is solid in the grid
        int shadow_row = -1;    // point/spot: its row in the lamps' shadow map, -1 without
    };

    Vector3 ambient{ 1.0f, 1.0f, 1.0f };
    Vector3 ground_light{ 1.0f, 1.0f, 1.0f }; // of `ambient`, from below
    float exposure = 0.0f; // 0: not filmic
    std::vector<Light> lights; // at most kMaxLights used
    Vector3 view_position{};
    float time = 0.0f;
    float specular_strength = 0.0f;
    float shininess = 32.0f;

    bool fog = false;
    Vector3 fog_color{};
    float fog_start = 0.0f;
    float fog_end = 1.0f;

    // Set by the shadow pass: which light (index into `lights`) casts
    // shadows, from which depth map. -1 = no shadows this frame.
    int shadow_light = -1;
    Matrix light_view_projection{};
    unsigned int shadow_map = 0;
    float shadow_texel = 0.0f;
    float shadow_world_texel = 0.0f; // in world units

    // The lamps' shadow map, 0: none.
    unsigned int lamp_shadow_map = 0;

    // renderer::LightGrid, its layers side by side in a picture, `grid_columns`
    // in a row. 0: none.
    unsigned int grid_texture = 0;
    Vector3 grid_corner{}; // in its own axes: z up
    Vector3 grid_size{};
    float grid_cell = 1.0f;
    float grid_columns = 1.0f;
    float grid_most = 0.0f;
    bool grid_sky = false;

    bool detailed = false; // Environment's
    float reflections = 0.0f;
};

// Every shader the 3D pass uses: the engine's lit shader, the depth-only
// one for the shadow pass, and games' custom ones (assets::ShaderAsset,
// used through components3d::Material). Compiles them (files first, the
// copies embedded at build time for the engine's own if the files are
// missing or broken), hot-reloads them when their files — or the files
// they #include — change, and sets their uniforms: per frame
// (SceneUniforms, to all of them) and per draw (skinning, checkerboard, a
// Material's params), skipping uploads when a value hasn't changed.
//
// Sources may use   #include "file"   (not a GLSL feature — resolved
// here): looked up next to the including file, then in the engine's
// shader directory, then among the engine's embedded files (e.g.
// "lighting.glsl", always available). Each file is included at most once
// per program; #line directives keep compile errors' line numbers right.
//
// Only ever used from the render thread.
class ShaderLibrary {
public:
    struct Program {
        Shader shader{};
        bool ok = false;
        // Draws many copies of a mesh in one call (lit_instanced.vs), each
        // placed by its per-instance matrix, see kInstanceLocation.
        bool instanced = false;

        // Sources, for hot reload. An empty vertex path means the engine's
        // lit vertex stage (what custom shaders get by default).
        std::string vertex_path;
        std::string fragment_path;
        long vertex_mtime = 0;
        long fragment_mtime = 0;
        // Built-in sources used for a stage whose file is missing (and,
        // for the engine's own programs at startup, when the files don't
        // compile). Null: no fallback for that stage.
        char const *fallback_vertex = nullptr;
        char const *fallback_fragment = nullptr;
        // Files pulled in through #include, with their modification times
        // as of the last build — edits to them hot-reload this program too.
        std::vector<std::pair<std::string, long>> includes;

        struct Locations {
            int use_skinning = -1;
            int checker_tile = -1;
            int checker_color = -1;
            int ambient = -1;
            int light_count = -1;
            int light_type = -1;
            int light_color = -1;
            int light_direction = -1;
            int light_position = -1;
            int light_range = -1;
            int light_inner_cos = -1;
            int light_outer_cos = -1;
            int light_stopped = -1;
            int light_shadow = -1;
            int lamp_shadow_map = -1;
            int view_position = -1;
            int time = -1;
            int specular_strength = -1;
            int shininess = -1;
            int fog_enabled = -1;
            int fog_color = -1;
            int fog_start = -1;
            int fog_end = -1;
            int shadow_light = -1;
            int light_view_proj = -1;
            int shadow_map = -1;
            int shadow_texel = -1;
            int specular_scale = -1;
            int instance_extras = -1;
            int bone_texture = -1;
            int ground_ambient = -1;
            int exposure = -1;
            int grid_sky = -1;
            int detailed = -1;
            int reflections = -1;
            int shadow_world_texel = -1;
            int surface = -1;
            int surface_wide = -1;
            int surface_deep = -1;
            int light_grid = -1;
            int grid_corner = -1;
            int grid_size = -1;
            int grid_cell = -1;
            int grid_columns = -1;
            int grid_most = -1;
        } loc;

        // Last per-draw values set on this program.
        int current_use_skinning = -1;
        float current_checker_tile = -1.0f;
        float current_specular_scale = -1.0f;
        int current_instance_extras = -1;
        int current_surface = -1;
        std::unordered_map<std::string, int> param_locations;
    };

    // Compiles the lit and depth programs from `shader_dir` (falling back
    // to the embedded copies). False if even those fail — then nothing is
    // lit and callers should use raylib's default shader.
    bool init(std::string shader_dir);
    void shutdown();
    bool ok() const { return _lit.ok; }

    Program &lit() { return _lit; }
    Program &depth() { return _depth; }
    Program &highlight() { return _highlight; }
    // The same two for instanced draws (lit_instanced.vs). Check ok: when
    // they didn't compile, draw one by one with the ones above.
    Program &lit_instanced() { return _lit_instanced; }
    Program &depth_instanced() { return _depth_instanced; }

    // Where lit_instanced.vs takes its per-instance matrix (locations 10
    // to 13), past every attribute raylib binds itself.
    static constexpr int kInstanceLocation = 10;
    // Texture unit a model's pose texture is bound to for its instanced
    // draws (lit_instanced.vs's boneTexture): above what DrawMesh binds
    // material maps to (0..11), below the shadow map's (15).
    static constexpr int kBoneTextureSlot = 14;

    // One of the engine's fragment shaders that draw over a whole picture
    // (ScreenEffects), its file or its embedded copy. Not hot-reloaded. Id 0
    // if it doesn't compile.
    Shader load_screen_shader(std::string const &name) const;

    // A game's shader (assets::ShaderAsset). An empty vertex path uses the
    // engine's lit vertex stage — most effects only need a fragment one.
    void add_custom(AssetId id, std::string const &vertex_path, std::string const &fragment_path);
    // The custom program for `id` if it compiled, else the lit one.
    Program &resolve(AssetId id);

    // Uploads the frame's values to every program (and binds the shadow
    // map). Remembered, so a program swapped in later by hot reload gets
    // them too.
    void set_scene(SceneUniforms const &scene);

    // Environment::surface_pictures. Does nothing for the directory it has.
    // `between`: called from time to time, it takes a while.
    void load_pictures(std::string const &dir, std::function<void()> const &between);

    // Per-draw state on `program` before a draw with it.
    // specular_scale: the surface's highlight strength (0 = matte).
    void prepare(Program &program, bool skinning, float checker_tile, ::Color checker_color,
        float specular_scale, components3d::Material const *material, components3d::Surface surface = components3d::Surface::Flat);
    // On an instanced program, after prepare: whether the instances'
    // matrices carry a pose and a tint (models) or not (cubes, spheres),
    // see lit_instanced.vs.
    void prepare_instanced(Program &program, bool extras);

    // Recompiles any program whose files changed (checked at most twice a
    // second). A failed compile keeps the running program. on_lit_swap is
    // told the lit program's old and new shaders, so materials holding the
    // old one can be repointed before it's released.
    void reload_if_changed(std::function<void(Shader const &old_shader, Shader const &new_shader)> const &on_lit_swap);

private:
    bool compile(Program &program, char const *fallback_vertex, char const *fallback_fragment);
    void find_locations(Program &program);
    void upload_scene(Program &program);
    std::string lit_vertex_source() const;

    std::string _dir;
    Program _lit;
    Program _depth;
    Program _highlight;
    Program _lit_instanced;
    Program _depth_instanced;
    std::unordered_map<AssetId, Program> _custom;
    SceneUniforms _scene;
    double _next_check = 0.0;

    void unload_pictures();
    struct SurfacePicture {
        Texture2D tone{};
        Texture2D relief{};
        float wide = 0.0f; // 0: none, computed
        float deep = 0.0f;
    };
    std::array<SurfacePicture, 16> _pictures; // by components3d::Surface
    std::string _pictures_from;
    int _bound_picture = -1;
};

}
