#include "graphics/raylibrenderer/ShaderLibrary.hpp"
#include "graphics/raylibrenderer/EmbeddedAssets.hpp"
#include "EmbeddedShaders.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <set>
#include <sstream>
#include <string_view>

namespace renderer {

namespace {

// How often shader files are checked for changes (hot reload).
constexpr double kCheckInterval = 0.5;

// Texture unit the shadow map is bound to for the whole frame: well above
// what raylib's DrawMesh binds material maps to (units 0..11), so no
// draw ever unbinds it.
constexpr int kShadowMapSlot = 15;
// The same, of the light grid.
constexpr int kLightGridSlot = 13;
// The same, of the lamps' shadow map.
constexpr int kLampShadowSlot = 16;
// Those of a surface: above what DrawMesh binds for our materials.
constexpr int kSurfaceSlot = 11, kReliefSlot = 12;
// components3d::Surface's, in the same order.
constexpr std::array<std::string_view, 16> kSurfaceNames{ "flat", "brick", "concrete", "wood", "fabric", "metal", "tiles", "planks", "grass", "asphalt",
    "carpet", "plaster", "panels", "stone", "rubble", "glow" };

// File contents; `found` is false if it doesn't exist.
std::string read_text(std::string const &path, bool &found)
{
    found = asset_exists(path);
    if (!found)
        return {};
    char *text = LoadFileText(path.c_str());
    found = text != nullptr;
    std::string content = text ? text : "";
    UnloadFileText(text);
    return content;
}

// The engine's shader files, embedded at build time — what an #include
// resolves to when the file isn't on disk.
char const *embedded_file(std::string const &name)
{
    if (name == "lighting.glsl")
        return embedded_shaders::lighting_glsl;
    if (name == "lit.vs")
        return embedded_shaders::lit_vs;
    if (name == "lit_instanced.vs")
        return embedded_shaders::lit_instanced_vs;
    if (name == "lit.fs")
        return embedded_shaders::lit_fs;
    if (name == "depth.fs")
        return embedded_shaders::depth_fs;
    if (name == "highlight.fs")
        return embedded_shaders::highlight_fs;
    if (name == "surface.glsl")
        return embedded_shaders::surface_glsl;
    if (name == "sky.fs")
        return embedded_shaders::sky_fs;
    if (name == "occlusion.fs")
        return embedded_shaders::occlusion_fs;
    if (name == "bloom.fs")
        return embedded_shaders::bloom_fs;
    if (name == "post.fs")
        return embedded_shaders::post_fs;
    if (name == "upscale.fs")
        return embedded_shaders::upscale_fs;
    return nullptr;
}

std::string directory_of(std::string const &path)
{
    std::size_t const slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

// Expands   #include "name"   lines, recursively (each file once).
// `base_dir` is where the source being expanded lives; `engine_dir` the
// engine's shader directory. Included files found on disk are recorded
// in `includes` with their modification time, for hot reload.
std::string preprocess(std::string const &source, std::string const &base_dir, std::string const &engine_dir,
    std::vector<std::pair<std::string, long>> &includes, std::set<std::string> &seen, int depth)
{
    std::istringstream in(source);
    std::ostringstream out;
    std::string line;
    int line_number = 0;
    while (std::getline(in, line)) {
        ++line_number;
        std::size_t const start = line.find_first_not_of(" \t");
        if (start == std::string::npos || line.compare(start, 8, "#include") != 0) {
            out << line << '\n';
            continue;
        }

        std::size_t const open = line.find('"', start);
        std::size_t const close = open == std::string::npos ? open : line.find('"', open + 1);
        if (close == std::string::npos) {
            out << line << '\n'; // malformed: let the GLSL compiler report it
            continue;
        }
        std::string const name = line.substr(open + 1, close - open - 1);
        if (seen.count(name) != 0 || depth > 8) {
            out << "// " << line << " (already included)\n";
            continue;
        }
        seen.insert(name);

        std::string content;
        std::string found_dir = base_dir;
        bool found = false;
        for (std::string const &dir : { base_dir, engine_dir }) {
            std::string const path = dir + "/" + name;
            content = read_text(path, found);
            if (found) {
                includes.emplace_back(path, GetFileModTime(path.c_str()));
                found_dir = dir;
                break;
            }
        }
        if (!found) {
            if (char const *embedded = embedded_file(name)) {
                content = embedded;
                found = true;
            }
        }
        if (!found) {
            TraceLog(LOG_WARNING, "SHADER: #include \"%s\" not found", name.c_str());
            out << line << '\n';
            continue;
        }

        out << preprocess(content, found_dir, engine_dir, includes, seen, depth + 1);
        // Back to the including file's own numbering for compile errors.
        out << "#line " << (line_number + 1) << '\n';
    }
    return out.str();
}

bool compiled(Shader const &shader)
{
    return shader.id != 0 && shader.id != rlGetShaderIdDefault();
}

// Compiles `program` from its files (falling back to its embedded sources
// for any missing file, and — if allowed — for the whole thing when the
// files don't compile). Records the files' modification times either way,
// so a broken file isn't retried until it's saved again. Returns an
// invalid shader (id 0) on failure.
Shader build(ShaderLibrary::Program &program, std::string const &engine_dir, bool allow_fallback_on_error)
{
    bool vertex_found = false;
    bool fragment_found = false;
    std::string vertex = read_text(program.vertex_path, vertex_found);
    std::string fragment = read_text(program.fragment_path, fragment_found);
    program.vertex_mtime = vertex_found ? GetFileModTime(program.vertex_path.c_str()) : 0;
    program.fragment_mtime = fragment_found ? GetFileModTime(program.fragment_path.c_str()) : 0;

    if (!vertex_found && program.fallback_vertex)
        vertex = program.fallback_vertex;
    if (!fragment_found && program.fallback_fragment)
        fragment = program.fallback_fragment;
    if (vertex.empty() || fragment.empty()) {
        TraceLog(LOG_WARNING, "SHADER: [%s] missing, no fallback", program.fragment_path.c_str());
        return Shader{};
    }

    program.includes.clear();
    auto expand = [&](std::string const &source, std::string const &path) {
        std::set<std::string> seen;
        return preprocess(source, directory_of(path), engine_dir, program.includes, seen, 0);
    };
    vertex = expand(vertex, program.vertex_path);
    fragment = expand(fragment, program.fragment_path);

    Shader shader = LoadShaderFromMemory(vertex.c_str(), fragment.c_str());
    if (compiled(shader)) {
        TraceLog(LOG_INFO, "SHADER: [%s] loaded", program.fragment_path.c_str());
        return shader;
    }
    TraceLog(LOG_WARNING, "SHADER: [%s] failed to compile (see above)", program.fragment_path.c_str());

    if (allow_fallback_on_error && program.fallback_vertex && program.fallback_fragment && (vertex_found || fragment_found)) {
        TraceLog(LOG_INFO, "SHADER: using the copy built into the renderer instead");
        // The embedded copies include each other by name: resolve those
        // against the embedded set only, never the broken files on disk.
        std::vector<std::pair<std::string, long>> unused;
        std::set<std::string> seen_vertex;
        std::set<std::string> seen_fragment;
        std::string const embedded_vertex = preprocess(program.fallback_vertex, "/nonexistent", "/nonexistent", unused, seen_vertex, 0);
        std::string const embedded_fragment = preprocess(program.fallback_fragment, "/nonexistent", "/nonexistent", unused, seen_fragment, 0);
        shader = LoadShaderFromMemory(embedded_vertex.c_str(), embedded_fragment.c_str());
        if (compiled(shader))
            return shader;
    }
    return Shader{};
}

bool changed_on_disk(ShaderLibrary::Program const &program)
{
    auto differs = [](std::string const &path, long recorded) {
        return FileExists(path.c_str()) && GetFileModTime(path.c_str()) != recorded;
    };
    if (differs(program.vertex_path, program.vertex_mtime) || differs(program.fragment_path, program.fragment_mtime))
        return true;
    return std::any_of(program.includes.begin(), program.includes.end(),
        [&](auto const &include) { return differs(include.first, include.second); });
}

void set_int(Shader const &shader, int loc, int value)
{
    if (loc >= 0)
        SetShaderValue(shader, loc, &value, SHADER_UNIFORM_INT);
}

void set_float(Shader const &shader, int loc, float value)
{
    if (loc >= 0)
        SetShaderValue(shader, loc, &value, SHADER_UNIFORM_FLOAT);
}

void set_vec3(Shader const &shader, int loc, Vector3 const &value)
{
    if (loc >= 0)
        SetShaderValue(shader, loc, &value, SHADER_UNIFORM_VEC3);
}

}

bool ShaderLibrary::init(std::string shader_dir)
{
    _dir = std::move(shader_dir);

    _lit.vertex_path = _dir + "/lit.vs";
    _lit.fragment_path = _dir + "/lit.fs";
    _lit.fallback_vertex = embedded_shaders::lit_vs;
    _lit.fallback_fragment = embedded_shaders::lit_fs;
    _lit.shader = build(_lit, _dir, true);
    _lit.ok = compiled(_lit.shader);

    _depth.vertex_path = _dir + "/lit.vs";
    _depth.fragment_path = _dir + "/depth.fs";
    _depth.fallback_vertex = embedded_shaders::lit_vs;
    _depth.fallback_fragment = embedded_shaders::depth_fs;
    _depth.shader = build(_depth, _dir, true);
    _depth.ok = compiled(_depth.shader);

    _highlight.vertex_path = _dir + "/lit.vs";
    _highlight.fragment_path = _dir + "/highlight.fs";
    _highlight.fallback_vertex = embedded_shaders::lit_vs;
    _highlight.fallback_fragment = embedded_shaders::highlight_fs;
    _highlight.shader = build(_highlight, _dir, true);
    _highlight.ok = compiled(_highlight.shader);

    // Optional: without them, everything is drawn one by one.
    _lit_instanced.instanced = true;
    _lit_instanced.vertex_path = _dir + "/lit_instanced.vs";
    _lit_instanced.fragment_path = _dir + "/lit.fs";
    _lit_instanced.fallback_vertex = embedded_shaders::lit_instanced_vs;
    _lit_instanced.fallback_fragment = embedded_shaders::lit_fs;
    _lit_instanced.shader = build(_lit_instanced, _dir, true);
    _lit_instanced.ok = compiled(_lit_instanced.shader);

    _depth_instanced.instanced = true;
    _depth_instanced.vertex_path = _dir + "/lit_instanced.vs";
    _depth_instanced.fragment_path = _dir + "/depth.fs";
    _depth_instanced.fallback_vertex = embedded_shaders::lit_instanced_vs;
    _depth_instanced.fallback_fragment = embedded_shaders::depth_fs;
    _depth_instanced.shader = build(_depth_instanced, _dir, true);
    _depth_instanced.ok = compiled(_depth_instanced.shader);

    for (Program *program : { &_lit, &_depth, &_highlight, &_lit_instanced, &_depth_instanced }) {
        if (program->ok) {
            find_locations(*program);
            upload_scene(*program);
        }
    }
    return _lit.ok;
}

void ShaderLibrary::shutdown()
{
    unload_pictures();
    for (Program *program : { &_lit, &_depth, &_highlight, &_lit_instanced, &_depth_instanced }) {
        if (program->ok)
            UnloadShader(program->shader);
        program->ok = false;
    }
    for (auto &[id, program] : _custom) {
        if (program.ok)
            UnloadShader(program.shader);
    }
    _custom.clear();
}

Shader ShaderLibrary::load_screen_shader(std::string const &name) const
{
    // The file, then the embedded copy if it doesn't compile.
    for (std::string const &dir : { _dir, std::string("/nonexistent") }) {
        bool found = false;
        std::string source = read_text(dir + "/" + name, found);
        if (!found)
            source = embedded_file(name);
        std::vector<std::pair<std::string, long>> includes;
        std::set<std::string> seen;
        Shader const shader = LoadShaderFromMemory(nullptr, preprocess(source, dir, dir, includes, seen, 0).c_str());
        if (compiled(shader))
            return shader;
        TraceLog(LOG_WARNING, "SHADER: [%s/%s] failed to compile (see above)", dir.c_str(), name.c_str());
    }
    return Shader{};
}

void ShaderLibrary::add_custom(AssetId id, std::string const &vertex_path, std::string const &fragment_path)
{
    Program &program = _custom[id];
    // Custom shaders without their own vertex stage get the engine's
    // (skinning, world position/normal for lighting) — including its
    // embedded copy if lit.vs isn't on disk.
    bool const lit_vertex = vertex_path.empty();
    program.vertex_path = lit_vertex ? _dir + "/lit.vs" : vertex_path;
    program.fragment_path = fragment_path;
    program.fallback_vertex = lit_vertex ? embedded_shaders::lit_vs : nullptr;

    program.shader = build(program, _dir, false);
    program.ok = compiled(program.shader);
    if (!program.ok) {
        TraceLog(LOG_WARNING, "SHADER: [%s] unusable for now — entities using it are drawn with the lit shader "
            "(fix and save the file: it's hot-reloaded)", fragment_path.c_str());
        return;
    }
    find_locations(program);
    upload_scene(program);
}

ShaderLibrary::Program &ShaderLibrary::resolve(AssetId id)
{
    auto it = _custom.find(id);
    return (it != _custom.end() && it->second.ok) ? it->second : _lit;
}

void ShaderLibrary::find_locations(Program &program)
{
    // DrawMeshInstanced feeds the per-instance matrices to the attribute
    // at locs[SHADER_LOC_MATRIX_MODEL] (raylib 5.5).
    if (program.instanced)
        program.shader.locs[SHADER_LOC_MATRIX_MODEL] = kInstanceLocation;
    Shader const &s = program.shader;
    Program::Locations &loc = program.loc;
    loc.use_skinning = GetShaderLocation(s, "useSkinning");
    loc.checker_tile = GetShaderLocation(s, "checkerTile");
    loc.checker_color = GetShaderLocation(s, "checkerColor");
    loc.ambient = GetShaderLocation(s, "ambient");
    loc.light_count = GetShaderLocation(s, "lightCount");
    loc.light_type = GetShaderLocation(s, "lightType");
    loc.light_color = GetShaderLocation(s, "lightColor");
    loc.light_direction = GetShaderLocation(s, "lightDirection");
    loc.light_position = GetShaderLocation(s, "lightPosition");
    loc.light_range = GetShaderLocation(s, "lightRange");
    loc.light_inner_cos = GetShaderLocation(s, "lightInnerCos");
    loc.light_outer_cos = GetShaderLocation(s, "lightOuterCos");
    loc.light_stopped = GetShaderLocation(s, "lightStopped");
    loc.light_shadow = GetShaderLocation(s, "lightShadow");
    loc.lamp_shadow_map = GetShaderLocation(s, "lampShadowMap");
    set_int(s, loc.lamp_shadow_map, kLampShadowSlot);
    loc.view_position = GetShaderLocation(s, "viewPosition");
    loc.time = GetShaderLocation(s, "time");
    loc.specular_strength = GetShaderLocation(s, "specularStrength");
    loc.shininess = GetShaderLocation(s, "shininess");
    loc.fog_enabled = GetShaderLocation(s, "fogEnabled");
    loc.fog_color = GetShaderLocation(s, "fogColor");
    loc.fog_start = GetShaderLocation(s, "fogStart");
    loc.fog_end = GetShaderLocation(s, "fogEnd");
    loc.shadow_light = GetShaderLocation(s, "shadowLight");
    loc.light_view_proj = GetShaderLocation(s, "lightViewProj");
    loc.shadow_map = GetShaderLocation(s, "shadowMap");
    loc.shadow_texel = GetShaderLocation(s, "shadowTexel");
    loc.specular_scale = GetShaderLocation(s, "specularScale");
    loc.instance_extras = GetShaderLocation(s, "instanceExtras");
    loc.bone_texture = GetShaderLocation(s, "boneTexture");
    loc.ground_ambient = GetShaderLocation(s, "groundAmbient");
    loc.exposure = GetShaderLocation(s, "exposure");
    loc.shadow_world_texel = GetShaderLocation(s, "shadowWorldTexel");
    loc.surface = GetShaderLocation(s, "surfaceKind");
    loc.light_grid = GetShaderLocation(s, "lightGrid");
    loc.grid_corner = GetShaderLocation(s, "gridCorner");
    loc.grid_size = GetShaderLocation(s, "gridSize");
    loc.grid_cell = GetShaderLocation(s, "gridCell");
    loc.grid_columns = GetShaderLocation(s, "gridColumns");
    loc.grid_most = GetShaderLocation(s, "gridMost");
    loc.grid_sky = GetShaderLocation(s, "gridSky");
    loc.detailed = GetShaderLocation(s, "detailed");
    loc.reflections = GetShaderLocation(s, "reflections");
    // Set once: nothing else ever binds a texture to that unit.
    set_int(s, loc.bone_texture, kBoneTextureSlot);
    set_int(s, loc.light_grid, kLightGridSlot);
    set_int(s, GetShaderLocation(s, "surfacePicture"), kSurfaceSlot);
    set_int(s, GetShaderLocation(s, "surfaceRelief"), kReliefSlot);
    loc.surface_wide = GetShaderLocation(s, "surfaceWide");
    loc.surface_deep = GetShaderLocation(s, "surfaceDeep");

    // A fresh program starts with every uniform at 0: forget what the
    // per-draw caches think is set.
    program.current_use_skinning = -1;
    program.current_checker_tile = -1.0f;
    program.current_specular_scale = -1.0f;
    program.current_instance_extras = -1;
    program.current_surface = -1;
    program.param_locations.clear();
}

void ShaderLibrary::load_pictures(std::string const &dir, std::function<void()> const &between)
{
    if (dir == _pictures_from)
        return;
    unload_pictures();
    _pictures_from = dir;
    if (dir.empty())
        return;
    char *const text = LoadFileText((dir + "/surfaces.txt").c_str());
    std::istringstream lines(text != nullptr ? text : "");
    UnloadFileText(text);
    std::string name;
    SurfacePicture picture;
    while (lines >> name >> picture.wide >> picture.deep) {
        between();
        auto const at = std::ranges::find(kSurfaceNames, name);
        if (at == kSurfaceNames.end() || picture.wide <= 0.0f) {
            TraceLog(LOG_WARNING, "SURFACE: [%s] no such surface, or no size", name.c_str());
            continue;
        }
        picture.tone = LoadTexture((dir + "/" + name + ".jpg").c_str());
        picture.relief = LoadTexture((dir + "/" + name + "_relief.jpg").c_str());
        // Without its two pictures: computed.
        if (picture.tone.id == 0 || picture.relief.id == 0) {
            UnloadTexture(picture.tone);
            UnloadTexture(picture.relief);
            continue;
        }
        for (Texture2D *texture : { &picture.tone, &picture.relief }) {
            GenTextureMipmaps(texture);
            SetTextureFilter(*texture, TEXTURE_FILTER_TRILINEAR);
            SetTextureFilter(*texture, TEXTURE_FILTER_ANISOTROPIC_4X);
            SetTextureWrap(*texture, TEXTURE_WRAP_REPEAT);
        }
        _pictures[static_cast<std::size_t>(at - kSurfaceNames.begin())] = picture;
    }
    for (Program *program : { &_lit, &_lit_instanced })
        program->current_surface = -1;
    for (auto &[id, program] : _custom)
        program.current_surface = -1;
}

void ShaderLibrary::unload_pictures()
{
    for (SurfacePicture &picture : _pictures) {
        if (picture.wide > 0.0f) {
            UnloadTexture(picture.tone);
            UnloadTexture(picture.relief);
        }
        picture = {};
    }
    _bound_picture = -1;
    _pictures_from.clear();
}

void ShaderLibrary::set_scene(SceneUniforms const &scene)
{
    _scene = scene;
    if (_scene.shadow_map != 0) {
        rlActiveTextureSlot(kShadowMapSlot);
        rlEnableTexture(_scene.shadow_map);
        rlActiveTextureSlot(0);
    }
    if (_scene.lamp_shadow_map != 0) {
        rlActiveTextureSlot(kLampShadowSlot);
        rlEnableTexture(_scene.lamp_shadow_map);
        rlActiveTextureSlot(0);
    }
    if (_scene.grid_texture != 0) {
        rlActiveTextureSlot(kLightGridSlot);
        rlEnableTexture(_scene.grid_texture);
        rlActiveTextureSlot(0);
    }
    for (Program *program : { &_lit, &_depth, &_highlight, &_lit_instanced, &_depth_instanced }) {
        if (program->ok)
            upload_scene(*program);
    }
    for (auto &[id, program] : _custom) {
        if (program.ok)
            upload_scene(program);
    }
}

void ShaderLibrary::upload_scene(Program &program)
{
    Shader const &s = program.shader;
    Program::Locations const &loc = program.loc;

    int type[SceneUniforms::kMaxLights]{};
    Vector3 color[SceneUniforms::kMaxLights]{};
    Vector3 direction[SceneUniforms::kMaxLights]{};
    Vector3 position[SceneUniforms::kMaxLights]{};
    float range[SceneUniforms::kMaxLights]{};
    float inner_cos[SceneUniforms::kMaxLights]{};
    float outer_cos[SceneUniforms::kMaxLights]{};
    int stopped[SceneUniforms::kMaxLights]{};
    int shadow_row[SceneUniforms::kMaxLights]{};
    int const count = static_cast<int>(std::min<std::size_t>(_scene.lights.size(), SceneUniforms::kMaxLights));
    for (int i = 0; i < count; ++i) {
        SceneUniforms::Light const &light = _scene.lights[static_cast<std::size_t>(i)];
        type[i] = static_cast<int>(light.type);
        color[i] = light.color;
        direction[i] = light.direction;
        position[i] = light.position;
        range[i] = light.range;
        inner_cos[i] = light.inner_cos;
        outer_cos[i] = light.outer_cos;
        stopped[i] = light.stopped ? 1 : 0;
        shadow_row[i] = _scene.lamp_shadow_map != 0 ? light.shadow_row : -1;
    }

    set_vec3(s, loc.ambient, _scene.ambient);
    set_vec3(s, loc.ground_ambient, Vector3Multiply(_scene.ambient, _scene.ground_light));
    set_float(s, loc.exposure, _scene.exposure);
    set_int(s, loc.light_count, count);
    if (count > 0) {
        auto set_array = [&](int location, void const *data, int uniform_type) {
            if (location >= 0)
                SetShaderValueV(s, location, data, uniform_type, count);
        };
        set_array(loc.light_type, type, SHADER_UNIFORM_INT);
        set_array(loc.light_color, color, SHADER_UNIFORM_VEC3);
        set_array(loc.light_direction, direction, SHADER_UNIFORM_VEC3);
        set_array(loc.light_position, position, SHADER_UNIFORM_VEC3);
        set_array(loc.light_range, range, SHADER_UNIFORM_FLOAT);
        set_array(loc.light_inner_cos, inner_cos, SHADER_UNIFORM_FLOAT);
        set_array(loc.light_outer_cos, outer_cos, SHADER_UNIFORM_FLOAT);
        set_array(loc.light_stopped, stopped, SHADER_UNIFORM_INT);
        set_array(loc.light_shadow, shadow_row, SHADER_UNIFORM_INT);
    }

    set_vec3(s, loc.view_position, _scene.view_position);
    set_float(s, loc.time, _scene.time);
    set_float(s, loc.specular_strength, _scene.specular_strength);
    set_float(s, loc.shininess, _scene.shininess);

    set_int(s, loc.fog_enabled, _scene.fog ? 1 : 0);
    set_vec3(s, loc.fog_color, _scene.fog_color);
    set_float(s, loc.fog_start, _scene.fog_start);
    set_float(s, loc.fog_end, _scene.fog_end);

    set_float(s, loc.grid_most, _scene.grid_texture != 0 ? _scene.grid_most : 0.0f);
    set_int(s, loc.grid_sky, _scene.grid_texture != 0 && _scene.grid_sky ? 1 : 0);
    set_int(s, loc.detailed, _scene.detailed ? 1 : 0);
    set_float(s, loc.reflections, _scene.reflections);
    if (_scene.grid_texture != 0) {
        set_vec3(s, loc.grid_corner, _scene.grid_corner);
        set_vec3(s, loc.grid_size, _scene.grid_size);
        set_float(s, loc.grid_cell, _scene.grid_cell);
        set_float(s, loc.grid_columns, _scene.grid_columns);
    }

    bool const shadows = _scene.shadow_light >= 0 && _scene.shadow_map != 0;
    set_int(s, loc.shadow_light, shadows ? _scene.shadow_light : -1);
    if (shadows) {
        if (loc.light_view_proj >= 0)
            SetShaderValueMatrix(s, loc.light_view_proj, _scene.light_view_projection);
        set_int(s, loc.shadow_map, kShadowMapSlot);
        set_float(s, loc.shadow_texel, _scene.shadow_texel);
        set_float(s, loc.shadow_world_texel, _scene.shadow_world_texel);
    }
}

void ShaderLibrary::prepare(Program &program, bool skinning, float checker_tile, ::Color checker_color,
    float specular_scale, components3d::Material const *material, components3d::Surface surface)
{
    Shader const &s = program.shader;
    int const use_skinning = skinning ? 1 : 0;
    if (program.loc.use_skinning >= 0 && use_skinning != program.current_use_skinning) {
        set_int(s, program.loc.use_skinning, use_skinning);
        program.current_use_skinning = use_skinning;
    }

    if (program.loc.checker_tile >= 0) {
        if (checker_tile != program.current_checker_tile) {
            set_float(s, program.loc.checker_tile, checker_tile);
            program.current_checker_tile = checker_tile;
        }
        if (checker_tile > 0.0f && program.loc.checker_color >= 0) {
            Vector4 const color = ColorNormalize(checker_color);
            SetShaderValue(s, program.loc.checker_color, &color, SHADER_UNIFORM_VEC4);
        }
    }

    if (program.loc.specular_scale >= 0 && specular_scale != program.current_specular_scale) {
        set_float(s, program.loc.specular_scale, specular_scale);
        program.current_specular_scale = specular_scale;
    }

    int const kind = static_cast<int>(surface);
    if (program.loc.surface >= 0 && kind != program.current_surface) {
        set_int(s, program.loc.surface, kind);
        program.current_surface = kind;
        set_float(s, program.loc.surface_wide, _pictures[static_cast<std::size_t>(kind)].wide);
        set_float(s, program.loc.surface_deep, _pictures[static_cast<std::size_t>(kind)].deep);
    }
    // The same units for every program.
    if (SurfacePicture const &picture = _pictures[static_cast<std::size_t>(kind)]; picture.wide > 0.0f && kind != _bound_picture) {
        _bound_picture = kind;
        rlDrawRenderBatchActive();
        rlActiveTextureSlot(kSurfaceSlot);
        rlEnableTexture(picture.tone.id);
        rlActiveTextureSlot(kReliefSlot);
        rlEnableTexture(picture.relief.id);
        rlActiveTextureSlot(0);
    }

    if (material == nullptr)
        return;
    for (components3d::Material::Param const &param : material->params) {
        auto [it, inserted] = program.param_locations.try_emplace(param.name, -1);
        if (inserted)
            it->second = GetShaderLocation(s, param.name.c_str());
        if (it->second < 0)
            continue;

        static constexpr int kTypes[] = { SHADER_UNIFORM_FLOAT, SHADER_UNIFORM_VEC2, SHADER_UNIFORM_VEC3, SHADER_UNIFORM_VEC4 };
        int const components = std::clamp(param.components, 1, 4);
        SetShaderValue(s, it->second, &param.value.x, kTypes[components - 1]);
    }
}

void ShaderLibrary::prepare_instanced(Program &program, bool extras)
{
    int const value = extras ? 1 : 0;
    if (program.loc.instance_extras >= 0 && value != program.current_instance_extras) {
        set_int(program.shader, program.loc.instance_extras, value);
        program.current_instance_extras = value;
    }
}

void ShaderLibrary::reload_if_changed(std::function<void(Shader const &, Shader const &)> const &on_lit_swap)
{
    if (GetTime() < _next_check)
        return;
    _next_check = GetTime() + kCheckInterval;

    auto reload = [&](Program &program, bool is_lit) {
        if (!changed_on_disk(program))
            return;
        Shader const fresh = build(program, _dir, false);
        if (!compiled(fresh)) {
            if (program.ok)
                TraceLog(LOG_WARNING, "SHADER: hot reload failed, keeping the previous one");
            return;
        }
        Shader const old = program.shader;
        bool const had_old = program.ok;
        program.shader = fresh;
        program.ok = true;
        find_locations(program);
        upload_scene(program);
        if (is_lit && had_old)
            on_lit_swap(old, fresh);
        if (had_old)
            UnloadShader(old);
        TraceLog(LOG_INFO, "SHADER: [%s] hot-reloaded", program.fragment_path.c_str());
    };

    reload(_lit, true);
    reload(_depth, false);
    reload(_highlight, false);
    reload(_lit_instanced, false);
    reload(_depth_instanced, false);
    for (auto &[id, program] : _custom)
        reload(program, false);
}

}
